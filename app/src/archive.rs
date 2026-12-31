//! Archives `.trans.zip` : création en parallèle, lecture, vérification et extraction.
//! Les archives de l'application d'origine se lisent aussi.

use crate::job::{Answer, Job};
use crate::scan::{Entry, Inventory, already_compressed, extension};
use crate::settings::{Compression, xml_value};
use crate::software::Software;
use crate::system::Machine;
use crate::volumes::{VolumeReader, VolumeWriter};
use crate::win::{self, SavedHives};
use serde::{Deserialize, Serialize};
use std::collections::{BTreeSet, HashMap, HashSet};
use std::fs::File;
use std::io::{BufWriter, Cursor, Read, Seek, SeekFrom, Write};
use std::os::windows::fs::OpenOptionsExt;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering::Relaxed};
use std::sync::mpsc::{TryRecvError, channel};
use std::sync::{Arc, Condvar, Mutex};
use std::time::{Duration, SystemTime};
use windows::Win32::Foundation::FILETIME;
use windows::Win32::Storage::FileSystem::FileTimeToLocalFileTime;
use windows::Win32::System::WindowsProgramming::{DosDateTimeToFileTime, FileTimeToDosDateTime};
use zip::write::SimpleFileOptions;
use zip::{AesMode, CompressionMethod, DateTime, ZipArchive, ZipWriter};

pub const EXTENSION: &str = ".trans.zip";
const MANIFEST: &str = "openwizz.json";
/// Nom du manifeste avant le changement de nom de l'application.
const FIRST_MANIFEST: &str = "profil-express.json";
const EXTRA: &str = "__dossiers__/";
const WALLPAPER: &str = "__fond-ecran__/";
/// Jusqu'à cette taille, les fichiers sont regroupés par lots.
const SMALL: u64 = 8 << 20;
/// Au-delà, un fichier est écrit en continu, sans passer en entier en mémoire.
const MEDIUM: u64 = 64 << 20;

// Noms de service des archives d'origine (voir MECHANICS.md).
const OLD_MANIFEST: &str = "transfer.transfer.xml";
const OLD_HIVE: &str = "81c5a8fa-085a-43c7-b2d5-0b20cda20279";
const OLD_WALLPAPER: &str = "ee26c452-2646-43c7-a12c-22f3bf3f2f2e";
const OLD_FOLDERS: &str = "19f5d17c-2c07-4490-aba0-32cd971a4f29";
const OLD_DATA: &str = "822868f4-b303-4c0a-a281-58a05e64fd38";

type Res<T> = Result<T, String>;

#[derive(Clone, Default, Serialize, Deserialize)]
#[serde(default)]
pub struct Manifest {
    pub version: u32,
    pub os: String,
    pub domain: String,
    pub user: String,
    pub sid: String,
    pub computer: String,
    pub profile_path: String,
    /// Secondes depuis 1970.
    pub created: u64,
    pub files: u64,
    pub bytes: u64,
    /// Décalage horaire des dates de l'archive, en unités de 100 ns.
    pub utc_offset: i64,
    pub extras: Vec<String>,
    pub skipped: Vec<String>,
    /// Octets de l'archive occupés par d'anciennes versions, après des mises à jour.
    pub stale: u64,
    /// Applications installées et réglages de l'ordinateur. Une ancienne version d'OpenWizz ignore ces champs.
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub apps: Vec<Software>,
    #[serde(skip_serializing_if = "Machine::is_empty")]
    pub machine: Machine,
    /// Vrai pour une archive de l'application d'origine.
    #[serde(skip)]
    pub legacy: bool,
}

impl Manifest {
    /// Domaine à proposer au retour : un compte propre à l'ancien ordinateur devient propre à celui-ci.
    pub fn new_domain(&self) -> String {
        if self.domain.eq_ignore_ascii_case(&self.computer) { String::new() } else { self.domain.clone() }
    }
}

// ---------------------------------------------------------------- dates

const EPOCH_1601: u64 = 11_644_473_600;

fn to_ticks(t: SystemTime) -> i64 {
    let since = t.duration_since(SystemTime::UNIX_EPOCH).unwrap_or_default();
    ((since.as_secs() + EPOCH_1601) * 10_000_000 + since.subsec_nanos() as u64 / 100) as i64
}

fn filetime(ticks: i64) -> FILETIME {
    FILETIME { dwLowDateTime: ticks as u32, dwHighDateTime: (ticks >> 32) as u32 }
}

fn ticks(f: FILETIME) -> i64 {
    ((f.dwHighDateTime as i64) << 32) | f.dwLowDateTime as i64
}

fn local_offset() -> i64 {
    let now = to_ticks(SystemTime::now());
    let mut local = FILETIME::default();
    unsafe { FileTimeToLocalFileTime(&filetime(now), &mut local) }.map_or(0, |_| ticks(local) - now)
}

fn to_dos(time: SystemTime, offset: i64) -> DateTime {
    let (mut date, mut clock) = (0, 0);
    unsafe { FileTimeToDosDateTime(&filetime(to_ticks(time) + offset), &mut date, &mut clock) }
        .ok()
        .and_then(|_| DateTime::try_from_msdos(date, clock).ok())
        .unwrap_or_default()
}

fn from_dos(time: DateTime, offset: i64) -> SystemTime {
    let mut file = FILETIME::default();
    match unsafe { DosDateTimeToFileTime(time.datepart(), time.timepart(), &mut file) } {
        Ok(_) => {
            let unix = (ticks(file) - offset).max(0) as u64 / 10_000_000;
            SystemTime::UNIX_EPOCH + Duration::from_secs(unix.saturating_sub(EPOCH_1601))
        }
        Err(_) => SystemTime::UNIX_EPOCH,
    }
}

// ---------------------------------------------------------------- création

pub struct PackOptions {
    pub dest: PathBuf,
    pub password: Option<String>,
    pub compression: Compression,
    /// Taille d'un morceau, ou un seul fichier.
    pub volume: Option<u64>,
    /// Disque dur : un seul lot est lu à la fois, la compression reste partagée entre les cœurs.
    pub one_at_a_time: bool,
    /// Fichiers du profil à lire ailleurs, car Windows les garde verrouillés.
    pub hives: SavedHives,
}

/// `C:\Data` devient `__dossiers__/C/Data/`, pour retrouver l'emplacement d'origine au retour.
pub fn extra_prefix(path: &Path) -> String {
    let text = path.to_string_lossy();
    let inner = match text.strip_prefix(r"\\") {
        Some(share) => format!("UNC/{}", share.replace('\\', "/")),
        None => text.replace(':', "").replace('\\', "/"),
    };
    format!("{EXTRA}{}/", inner.trim_matches('/'))
}

struct Packer<'a> {
    inv: &'a Inventory,
    opts: &'a PackOptions,
    offset: i64,
}

impl Packer<'_> {
    fn path(&self, e: &Entry) -> PathBuf {
        let saved = self.opts.hives.0.iter().find(|h| e.root == 0 && h.0.eq_ignore_ascii_case(&e.rel));
        saved.map_or_else(|| self.inv.roots[e.root as usize].path.join(&*e.rel), |h| h.1.clone())
    }

    fn name(&self, e: &Entry) -> String {
        entry_name(self.inv, e)
    }

    fn level(&self, e: &Entry) -> Option<i64> {
        self.opts.compression.level().filter(|_| !already_compressed(&extension(&e.rel)))
    }

    fn options(&self, e: &Entry, level: Option<i64>, large: bool) -> zip::write::FileOptions<'_, '_, ()> {
        file_options(level, self.opts.password.as_deref()).last_modified_time(to_dos(e.modified, self.offset)).large_file(large)
    }

    fn read(&self, e: &Entry) -> std::io::Result<Vec<u8>> {
        let mut data = Vec::with_capacity(e.size as usize);
        open_shared(&self.path(e))?.read_to_end(&mut data)?;
        Ok(data)
    }

    /// Ajoute un fichier. Un petit est lu d'un coup : en cas d'erreur, rien n'est écrit dans l'archive.
    fn add<W: Write + Seek>(&self, zip: &mut ZipWriter<W>, e: &Entry, job: &Job) -> std::io::Result<()> {
        if e.size > SMALL { self.add_big(zip, e, &mut open_shared(&self.path(e))?, job) } else { self.add_small(zip, e, &self.read(e)?) }
    }

    fn add_small<W: Write + Seek>(&self, zip: &mut ZipWriter<W>, e: &Entry, data: &[u8]) -> std::io::Result<()> {
        zip.start_file(self.name(e), self.options(e, self.level(e), data.len() as u64 > u32::MAX as u64))?;
        zip.write_all(data)
    }

    fn add_big<W: Write + Seek>(&self, zip: &mut ZipWriter<W>, e: &Entry, file: &mut (impl Read + Seek), job: &Job) -> std::io::Result<()> {
        let level = self.level(e).filter(|_| shrinks(file, e.size));
        file.rewind()?;
        zip.start_file(self.name(e), self.options(e, level, true))?;
        let result = copy(file, zip, job);
        if result.is_err() {
            zip.abort_file()?;
        }
        result
    }
}

fn entry_name(inv: &Inventory, e: &Entry) -> String {
    format!("{}{}", inv.roots[e.root as usize].prefix, e.rel.replace('\\', "/"))
}

fn file_options<'a>(level: Option<i64>, password: Option<&'a str>) -> zip::write::FileOptions<'a, 'a, ()> {
    let method = if level.is_some() { CompressionMethod::Deflated } else { CompressionMethod::Stored };
    let options = zip::write::FileOptions::<()>::default().compression_method(method).compression_level(level);
    match password {
        Some(p) => options.with_aes_encryption(AesMode::Aes256, p),
        None => options,
    }
}

fn open_shared(path: &Path) -> std::io::Result<File> {
    // Sémantique de sauvegarde : avec les droits administrateur, lit aussi les fichiers des autres comptes.
    File::options().read(true).custom_flags(0x0200_0000).open(path)
}

/// Essaie trois extraits du fichier. Un jeu ou une base chiffrée ne rétrécit pas : le stocker tel quel
/// donne la même taille, bien plus vite.
fn shrinks(file: &mut (impl Read + Seek), size: u64) -> bool {
    const PART: usize = 1 << 16;
    let mut sample = vec![0; 3 * PART];
    for (i, part) in sample.chunks_exact_mut(PART).enumerate() {
        if file.seek(SeekFrom::Start(size / 4 * (i as u64 + 1))).and_then(|_| file.read_exact(part)).is_err() {
            return true;
        }
    }
    let mut zip = ZipWriter::new(Cursor::new(vec![]));
    let written = zip.start_file("x", file_options(Some(1), None)).is_ok() && zip.write_all(&sample).is_ok();
    !written || zip.finish().is_ok_and(|c| c.into_inner().len() < sample.len() / 100 * 97)
}

/// Limite la mémoire prise par les lots lus mais pas encore écrits dans l'archive.
struct Budget(Mutex<u64>, Condvar);

impl Budget {
    fn take(&self, bytes: u64, stop: impl Fn() -> bool) -> bool {
        let mut free = self.0.lock().unwrap();
        while *free < bytes {
            if stop() {
                return false;
            }
            free = self.1.wait_timeout(free, Duration::from_millis(100)).unwrap().0;
        }
        *free -= bytes;
        true
    }

    fn give(&self, bytes: u64) {
        *self.0.lock().unwrap() += bytes;
        self.1.notify_all();
    }
}

fn copy(from: &mut impl Read, to: &mut impl Write, job: &Job) -> std::io::Result<()> {
    let mut buffer = vec![0; 1 << 18];
    loop {
        if job.cancelled() {
            return Err(std::io::Error::other(crate::job::cancelled_text()));
        }
        let n = from.read(&mut buffer)?;
        if n == 0 {
            return Ok(());
        }
        to.write_all(&buffer[..n])?;
        job.done.fetch_add(n as u64, Relaxed);
    }
}

/// Fichiers que l'application d'origine ignore sans question quand ils sont illisibles.
fn ignorable(rel: &str, error: &std::io::Error) -> bool {
    let name = rel.rsplit('\\').next().unwrap_or(rel).to_lowercase();
    let ext = extension(&name);
    error.kind() == std::io::ErrorKind::NotFound
        || ["index.dat", "hgfs.dat", "msimgsiz.dat", "fxsapidebuglogfile.txt"].contains(&name.as_str())
        || is_hive(&name)
        || ["", ".db", ".log", ".log1", ".tmp", ".dat", ".etl", ".shadow", ".ini", ".lock"].contains(&ext.as_str())
        || ext.starts_with(".leveldb")
        || ext.starts_with(".localstorage")
}

fn is_hive(name: &str) -> bool {
    let name = name.to_lowercase();
    name.starts_with("ntuser.dat") || name.starts_with("usrclass.dat")
}

/// Archive écrite mais pas encore à sa place : `writer.commit()` la valide, sinon elle est effacée.
pub struct Packed {
    pub writer: VolumeWriter,
    pub bytes: u64,
    pub manifest: Manifest,
}

/// Un lot compressé en mémoire, prêt à rejoindre l'archive.
struct Batch<'a> {
    zip: Vec<u8>,
    failures: Vec<(&'a Entry, std::io::Error)>,
    files: u64,
    bytes: u64,
    /// Mémoire à rendre au budget.
    weight: u64,
}

/// Prévient les fils qui attendent de la mémoire, même si l'écriture s'arrête sur une erreur.
struct End<'a>(&'a AtomicBool);

impl Drop for End<'_> {
    fn drop(&mut self) {
        self.0.store(true, Relaxed);
    }
}

fn fail(e: impl std::fmt::Display) -> String {
    trf!("Écriture de l'archive : {e}", "Writing the archive: {e}")
}

/// Crée l'archive.
pub fn pack(inv: &Inventory, mut manifest: Manifest, wallpaper: Option<&Path>, opts: &PackOptions, job: &Job) -> Res<Packed> {
    let writer = VolumeWriter::create(&opts.dest, opts.volume).map_err(fail)?;
    let mut zip = ZipWriter::new(BufWriter::with_capacity(1 << 20, writer));
    manifest.utc_offset = local_offset();
    let manifest = fill(&mut zip, inv, manifest, wallpaper, opts, job)?;
    let writer = zip.finish().map_err(fail)?.into_inner().map_err(fail)?;
    writer.sync().map_err(fail)?;
    Ok(Packed { bytes: writer.len(), writer, manifest })
}

/// Ajoute à l'archive les fichiers de l'inventaire, puis son manifeste. Les fichiers petits et moyens sont
/// compressés sur tous les cœurs ; ce fil assemble les lots et traite les gros fichiers entre deux.
fn fill<W: Write + Seek>(zip: &mut ZipWriter<W>, inv: &Inventory, mut manifest: Manifest, wallpaper: Option<&Path>, opts: &PackOptions, job: &Job) -> Res<Manifest> {
    let packer = Packer { inv, opts, offset: manifest.utc_offset };

    // L'archive ne doit pas se contenir elle-même. Le nom seul écarte presque tout, sans composer le chemin.
    let dest = opts.dest.to_string_lossy().to_lowercase();
    let dest_name = dest.rsplit('\\').next().unwrap_or(&dest);
    let own = |e: &Entry| {
        e.rel.rsplit('\\').next().is_some_and(|name| name.to_lowercase().starts_with(dest_name)) && {
            let path = packer.path(e).to_string_lossy().to_lowercase();
            dest.get(2..).is_some_and(|d| path.find(d).is_some_and(|at| at + d.len() == path.len() || path[at + d.len()..].starts_with('.')))
        }
    };
    let mut batches: Vec<Vec<&Entry>> = vec![];
    let mut small: Vec<&Entry> = vec![];
    let mut big: Vec<&Entry> = vec![];
    let mut weight = 0;
    for e in inv.entries.iter().filter(|e| !own(e)) {
        if e.dir {
            let options = SimpleFileOptions::default().last_modified_time(to_dos(e.modified, packer.offset));
            zip.add_directory(packer.name(e), options).map_err(fail)?;
        } else if e.size > MEDIUM {
            big.push(e);
        } else if e.size > SMALL {
            batches.push(vec![e]);
        } else {
            if weight > SMALL || small.len() >= 512 {
                batches.push(std::mem::take(&mut small));
                weight = 0;
            }
            weight += e.size;
            small.push(e);
        }
    }
    batches.push(small);

    let workers = std::thread::available_parallelism().map_or(4, |n| n.get()).clamp(1, 16);
    let next = AtomicUsize::new(0);
    let mut failures: Vec<(&Entry, std::io::Error)> = vec![];
    let mut written = (0u64, 0u64);
    let budget = Budget(Mutex::new((win::free_memory() / 4).clamp(256 << 20, 2 << 30)), Condvar::new());
    let ended = AtomicBool::new(false);
    let disk = Mutex::new(());
    std::thread::scope(|scope| -> Res<()> {
        let _end = End(&ended);
        let (tx, rx) = channel::<Res<Batch>>();
        for _ in 0..workers {
            let (tx, next, batches, packer, budget, ended, disk) = (tx.clone(), &next, &batches, &packer, &budget, &ended, &disk);
            scope.spawn(move || {
                while let Some(list) = batches.get(next.fetch_add(1, Relaxed)) {
                    // Lu d'avance, un lot occupe la mémoire deux fois : tel quel, puis compressé.
                    let weight = list.iter().map(|e| e.size).sum::<u64>() * if opts.one_at_a_time { 2 } else { 1 };
                    if !budget.take(weight, || job.cancelled() || ended.load(Relaxed)) {
                        return;
                    }
                    let mut mini = ZipWriter::new(Cursor::new(Vec::new()));
                    let mut batch = Batch { zip: vec![], failures: vec![], files: 0, bytes: 0, weight };
                    let mut ready = vec![];
                    if opts.one_at_a_time {
                        let _turn = disk.lock().unwrap();
                        ready = list.iter().take_while(|_| !job.cancelled()).map(|e| packer.read(e)).collect();
                    }
                    let mut ready = ready.into_iter();
                    for e in list {
                        if job.cancelled() {
                            return;
                        }
                        if e.size <= SMALL {
                            job.done.fetch_add(e.size, Relaxed);
                        }
                        let added = match ready.next() {
                            Some(Ok(data)) if e.size > SMALL => packer.add_big(&mut mini, e, &mut Cursor::new(data), job),
                            Some(Ok(data)) => packer.add_small(&mut mini, e, &data),
                            Some(Err(error)) => Err(error),
                            None => packer.add(&mut mini, e, job),
                        };
                        match added {
                            Ok(()) => {
                                batch.files += 1;
                                batch.bytes += e.size;
                            }
                            Err(error) => batch.failures.push((*e, error)),
                        }
                        job.files.fetch_add(1, Relaxed);
                    }
                    if let Some(e) = list.last() {
                        job.current(&e.rel);
                    }
                    let done = mini.finish().map(|c| Batch { zip: c.into_inner(), ..batch }).map_err(|e| e.to_string());
                    if tx.send(done).is_err() {
                        return;
                    }
                }
            });
        }
        drop(tx);
        let mut big = big.into_iter();
        loop {
            job.check()?;
            let message = match rx.try_recv() {
                Ok(m) => Some(m),
                Err(TryRecvError::Disconnected) if big.len() == 0 => break,
                // Les gros fichiers attendent que les autres soient lus.
                Err(TryRecvError::Empty) if opts.one_at_a_time => rx.recv().ok(),
                Err(_) => match big.next() {
                    Some(e) => {
                        job.current(&e.rel);
                        match packer.add(zip, e, job) {
                            Ok(()) => written = (written.0 + 1, written.1 + e.size),
                            Err(error) => failures.push((e, error)),
                        }
                        job.files.fetch_add(1, Relaxed);
                        None
                    }
                    None => rx.recv().ok(),
                },
            };
            if let Some(batch) = message {
                let batch = batch.map_err(fail)?;
                let mini = ZipArchive::new(Cursor::new(batch.zip)).map_err(fail)?;
                zip.merge_archive(mini).map_err(fail)?;
                budget.give(batch.weight);
                failures.extend(batch.failures);
                written = (written.0 + batch.files, written.1 + batch.bytes);
            }
        }
        Ok(())
    })?;
    job.check()?;

    for (e, mut error) in failures {
        let shown = e.rel.replace('/', "\\");
        // Un verrou ne dure souvent qu'un instant : un second essai passe avant toute question.
        let mut again = error.kind() != std::io::ErrorKind::NotFound;
        loop {
            // Un disque plein ne se règle pas en ignorant des fichiers.
            if error.kind() == std::io::ErrorKind::StorageFull {
                return Err(tr!("Il n'y a plus assez de place sur le disque de destination.", "There isn't enough space left on the destination drive.").into());
            }
            let retry = std::mem::take(&mut again);
            if !retry && ignorable(&e.rel, &error) {
                manifest.skipped.push(shown);
                break;
            }
            match if retry { Answer::Retry } else { job.ask(&shown, &error.to_string()) } {
                Answer::Abort => return Err(crate::job::cancelled_text().into()),
                Answer::Retry => match packer.add(zip, e, job) {
                    Ok(()) => {
                        written = (written.0 + 1, written.1 + e.size);
                        break;
                    }
                    Err(new) => error = new,
                },
                Answer::Ignore | Answer::AlwaysIgnore => {
                    job.warn(trf!("Fichier non copié : {shown} ({error})", "File not copied: {shown} ({error})"));
                    manifest.skipped.push(shown);
                    break;
                }
            }
        }
    }

    let options = file_options(Some(6), opts.password.as_deref());
    if let Some(image) = wallpaper
        && let Ok(data) = std::fs::read(image)
    {
        let name = image.file_name().unwrap_or_default().to_string_lossy();
        zip.start_file(format!("{WALLPAPER}{name}"), options).map_err(fail)?;
        zip.write_all(&data).map_err(fail)?;
    }
    manifest.files += written.0;
    manifest.bytes += written.1;
    manifest.version = 1;
    manifest.created = SystemTime::now().duration_since(SystemTime::UNIX_EPOCH).unwrap_or_default().as_secs();
    zip.start_file(MANIFEST, options).map_err(fail)?;
    zip.write_all(&serde_json::to_vec_pretty(&manifest).map_err(fail)?).map_err(fail)?;
    Ok(manifest)
}

// ---------------------------------------------------------------- mise à jour

/// Fichier de l'archive, lu puis écrit au même endroit.
struct InPlace(BufWriter<File>);

impl Read for InPlace {
    fn read(&mut self, buf: &mut [u8]) -> std::io::Result<usize> {
        self.0.flush()?;
        self.0.get_mut().read(buf)
    }
}

impl Write for InPlace {
    fn write(&mut self, buf: &[u8]) -> std::io::Result<usize> {
        self.0.write(buf)
    }

    fn flush(&mut self) -> std::io::Result<()> {
        self.0.flush()
    }
}

impl Seek for InPlace {
    fn seek(&mut self, to: SeekFrom) -> std::io::Result<u64> {
        self.0.seek(to)
    }
}

/// Octets gardés avant la table finale, pour reconnaître l'archive au moment d'annuler.
const MARK: u64 = 4096;

fn journal(archive: &Path) -> PathBuf {
    let mut name = archive.as_os_str().to_owned();
    name.push(".annulation");
    name.into()
}

/// Met de côté la table finale de l'archive, qui commence à `start`. Une mise à jour n'écrit qu'à partir de là.
fn save_table(archive: &Path, start: u64) -> std::io::Result<()> {
    let mut file = File::open(archive)?;
    file.seek(SeekFrom::Start(start.saturating_sub(MARK)))?;
    let mut data = start.to_le_bytes().to_vec();
    file.read_to_end(&mut data)?;
    // Écrit à côté puis renommé : un journal incomplet n'est jamais pris pour un vrai.
    let temp = journal(archive).with_extension("tmp");
    let mut out = File::create(&temp)?;
    out.write_all(&data)?;
    out.sync_all()?;
    drop(out);
    std::fs::rename(temp, journal(archive))
}

/// Annule une mise à jour inachevée, après une erreur ou une coupure : l'archive redevient comme avant.
fn undo_update(archive: &Path) -> std::io::Result<()> {
    let data = match std::fs::read(journal(archive)) {
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(()),
        data => data?,
    };
    let (start, data) = data.split_first_chunk::<8>().ok_or(std::io::ErrorKind::InvalidData)?;
    let start = u64::from_le_bytes(*start);
    let (mark, table) = data.split_at_checked(start.min(MARK) as usize).ok_or(std::io::ErrorKind::InvalidData)?;
    // Personne d'autre : une mise à jour encore en cours, dans une autre fenêtre, ne doit pas être coupée.
    let mut file = File::options().read(true).write(true).share_mode(1).open(archive)?;
    file.seek(SeekFrom::Start(start - mark.len() as u64))?;
    let mut found = vec![0; mark.len()];
    // Une autre archive a pris cette place entre-temps : ce journal n'est pas le sien.
    if file.read_exact(&mut found).is_ok() && found == mark {
        file.set_len(start)?;
        file.write_all(table)?;
        file.sync_all()?;
    }
    drop(file);
    std::fs::remove_file(journal(archive))
}

pub struct Updated {
    pub manifest: Manifest,
    pub archive_bytes: u64,
    /// Fichiers ajoutés ou remplacés, inchangés, et retirés.
    pub written: u64,
    pub kept: u64,
    pub removed: u64,
}

/// Met l'archive à jour sur place : seuls les fichiers nouveaux ou modifiés sont lus et écrits, à la suite des autres.
/// En cas d'erreur, d'arrêt ou de coupure, l'archive redevient comme avant.
pub fn update(old: &Archive, mut inv: Inventory, mut manifest: Manifest, wallpaper: Option<&Path>, opts: &PackOptions, verify: bool, job: &Job) -> Res<Updated> {
    let names = old.zip.file_names().map(|n| Ok(n?.into_owned())).collect::<zip::result::ZipResult<Vec<String>>>().map_err(fail)?;
    let mut before: HashMap<&str, usize> = names.iter().enumerate().map(|(i, n)| (n.as_str(), i)).collect();
    let mut hidden: Vec<usize> = vec![];
    let (mut kept, mut kept_bytes) = (0, 0);
    // Les dates du zip suivent l'heure locale de l'archive : le même décalage sert à tous ses fichiers.
    manifest.utc_offset = old.manifest.utc_offset;
    let mut entries = std::mem::take(&mut inv.entries);
    entries.retain(|e| {
        let name = entry_name(&inv, e);
        let Some(i) = before.remove(if e.dir { format!("{name}/") } else { name.clone() }.as_str()) else { return true };
        if e.dir {
            return false;
        }
        let item = &old.items[i];
        let gap = e.modified.duration_since(item.modified).unwrap_or_else(|e| e.duration());
        // Windows ne redate pas toujours le registre d'une session ouverte : il est repris à chaque fois.
        let hive = is_hive(name.rsplit('/').next().unwrap_or(&name));
        let same = !hive && item.size == e.size && gap <= Duration::from_secs(2);
        let saved = opts.hives.0.iter().any(|h| e.root == 0 && h.0.eq_ignore_ascii_case(&e.rel));
        if same || (!saved && open_shared(&inv.roots[e.root as usize].path.join(&*e.rel)).is_err()) {
            if !same {
                // Illisible en ce moment : mieux vaut l'ancienne version que plus rien.
                job.info(trf!("Ancienne version gardée : {}", "Previous version kept: {}", e.rel));
            }
            kept += 1;
            kept_bytes += item.size;
            return false;
        }
        hidden.push(i);
        true
    });
    let rewritten = hidden.len() as u64;
    inv.entries = entries;
    // Ce qui n'est plus dans le profil quitte l'archive, sauf si un dossier n'a pas pu être lu : il a pu y rester.
    let mut removed = 0;
    for (name, i) in before {
        let item = &old.items[i];
        let service = match item.place {
            Place::Internal => true,
            Place::Wallpaper(_) => wallpaper.is_some(),
            _ => false,
        };
        if service || (!matches!(item.place, Place::Wallpaper(_)) && inv.unreadable.is_empty()) {
            hidden.push(i);
            removed += (!service && !item.dir) as u64;
        } else if !name.ends_with('/') && !service {
            kept += 1;
            kept_bytes += item.size;
        }
    }
    if !inv.unreadable.is_empty() {
        job.info(tr!("Des dossiers n'ont pas pu être lus : rien n'est retiré de l'archive.", "Some folders couldn't be read: nothing is removed from the archive."));
    }
    let reader = old.zip.clone();
    let stale: u64 = hidden.iter().filter_map(|&i| reader.by_index_data(i).ok()).map(|f| f.compressed_size()).sum();
    drop(reader);
    manifest.stale = old.manifest.stale + stale;
    (manifest.files, manifest.bytes) = (kept, kept_bytes);
    job.step(tr!("Ajout à l'archive", "Adding to the archive"), inv.bytes());

    let path = &opts.dest;
    undo_update(path).map_err(fail)?;
    let work = || -> Res<Updated> {
        // Les autres programmes peuvent lire l'archive pendant ce temps, pas l'écrire.
        let file = File::options().read(true).write(true).share_mode(1).open(path).map_err(fail)?;
        let mut zip = ZipWriter::new_append(InPlace(BufWriter::with_capacity(1 << 20, file))).map_err(fail)?;
        let start = zip.get_ref().and_then(|f| f.0.get_ref().stream_position().ok()).ok_or_else(|| fail("position"))?;
        save_table(path, start).map_err(fail)?;
        // Sans l'ancienne table, il ne peut rien en rester après la nouvelle si elle est plus courte.
        zip.get_ref().map_or(Ok(()), |f| f.0.get_ref().set_len(start)).map_err(fail)?;
        for i in &hidden {
            zip.hide_file(&names[*i]).map_err(fail)?;
        }
        let first_new = names.len() - hidden.len();
        let base = manifest.files;
        let manifest = fill(&mut zip, &inv, manifest, wallpaper, opts, job)?;
        let file = zip.finish().map_err(fail)?.0.into_inner().map_err(fail)?;
        file.sync_all().map_err(fail)?;
        drop(file);
        let new = Archive::read(path, opts.password.as_deref()).map_err(|_| tr!("L'archive écrite ne se relit pas.", "The new archive can't be read back."))?;
        if verify {
            job.step(tr!("Vérification de l'archive", "Checking the archive"), new.items[first_new..].iter().map(|i| i.size).sum());
            if let Some(bad) = new.verify_from(first_new, job)?.first() {
                return Err(trf!("L'archive est abîmée ({bad}).", "The archive is damaged ({bad})."));
            }
        }
        let written = manifest.files - base;
        Ok(Updated { archive_bytes: new.archive_bytes, manifest, written, kept, removed })
    };
    match work() {
        Ok(done) => {
            // Sans journal, la mise à jour est définitive.
            std::fs::remove_file(journal(path)).map_err(fail)?;
            job.info(trf!("Fichiers modifiés remplacés : {}", "Changed files replaced: {}", crate::format::number(rewritten)));
            Ok(done)
        }
        Err(e) => {
            undo_update(path).map_err(|undo| trf!("{e} L'archive sera remise dans son état d'avant à sa prochaine ouverture ({undo}).", "{e} The archive will be put back to its previous state the next time it's opened ({undo})."))?;
            Err(e)
        }
    }
}

// ---------------------------------------------------------------- lecture

/// Ce qu'un élément de l'archive devient une fois restauré.
#[derive(Clone, PartialEq, Debug)]
pub enum Place {
    /// Chemin relatif au profil.
    Profile(String),
    /// Dossier en plus : emplacement d'origine, et chemin de repli.
    Extra(PathBuf, String),
    Wallpaper(String),
    /// Données de service, jamais extraites.
    Internal,
}

#[derive(Clone)]
pub struct Item {
    pub index: usize,
    pub place: Place,
    pub size: u64,
    pub modified: SystemTime,
    pub dir: bool,
}

#[derive(Clone)]
pub struct Archive {
    pub path: PathBuf,
    pub manifest: Manifest,
    /// Partagés : copier l'archive ne recopie pas des centaines de milliers d'éléments.
    pub items: Arc<Vec<Item>>,
    pub encrypted: bool,
    pub archive_bytes: u64,
    pub files: u64,
    pub bytes: u64,
    /// Le registre du profil est présent : l'archive peut devenir un profil Windows complet.
    pub has_registry: bool,
    pub has_extras: bool,
    /// Emplacements d'origine des dossiers en plus, sans leurs sous-dossiers.
    pub extra_folders: Vec<PathBuf>,
    password: Option<String>,
    /// Rangée sur un disque dur.
    spins: bool,
    zip: ZipArchive<VolumeReader>,
}

pub enum OpenError {
    NeedPassword,
    WrongPassword,
    Other(String),
}

/// Refuse tout nom qui sortirait du dossier de destination.
fn safe_relative(name: &str) -> Option<String> {
    let parts: Vec<&str> = name.split(['/', '\\']).filter(|p| !p.is_empty()).collect();
    // « .. » suivi d'espaces ou de points mène aussi au dossier parent sous Windows.
    let bad = |p: &&str| p.trim_matches(['.', ' ']).is_empty() || p.contains([':', '\0', '*', '?', '"', '<', '>', '|']);
    (!parts.is_empty() && !parts.iter().any(|p| bad(&p))).then(|| parts.join("\\"))
}

fn place(name: &str, has_hive: &dyn Fn(&str) -> bool) -> Option<Place> {
    let rel = safe_relative(name)?;
    let lower = rel.to_lowercase();
    if [MANIFEST, FIRST_MANIFEST, OLD_MANIFEST, OLD_FOLDERS].contains(&lower.as_str()) {
        return Some(Place::Internal);
    }
    if lower == OLD_WALLPAPER {
        return Some(Place::Wallpaper(tr!("Fond d'écran.jpg", "Wallpaper.jpg").into()));
    }
    if let Some(rest) = name.strip_prefix(WALLPAPER) {
        return Some(Place::Wallpaper(safe_relative(rest)?));
    }
    if let Some(rest) = name.strip_prefix(EXTRA) {
        let rest = safe_relative(rest)?;
        let (head, tail) = rest.split_once('\\').unwrap_or((&rest, ""));
        let origin = match head {
            "UNC" => PathBuf::from(format!(r"\\{tail}")),
            d if d.len() == 1 && d.as_bytes()[0].is_ascii_alphabetic() => PathBuf::from(format!("{d}:\\{tail}")),
            _ => return None,
        };
        return Some(Place::Extra(origin, rest));
    }
    if let Some(rest) = lower.strip_prefix(OLD_DATA) {
        let service = rest.is_empty() || rest == "\\exportedregistrykeys.dat" || rest.starts_with("\\registry");
        // L'emplacement d'origine n'est pas noté dans ces archives : le chemin vide force le repli.
        let kept = rel[OLD_DATA.len()..].trim_start_matches('\\').to_string();
        return Some(if service { Place::Internal } else { Place::Extra(PathBuf::new(), kept) });
    }
    if let Some(dir) = lower.strip_suffix(OLD_HIVE) {
        let real = format!("{}{}", &rel[..dir.len()], if dir.is_empty() { "NTUSER.DAT" } else { "UsrClass.dat" });
        return Some(if has_hive(&real.to_lowercase()) { Place::Internal } else { Place::Profile(real) });
    }
    Some(Place::Profile(rel))
}

impl Archive {
    pub fn open(path: &Path, password: Option<&str>) -> Result<Self, OpenError> {
        undo_update(path).map_err(|e| OpenError::Other(trf!("Une mise à jour de cette archive est en cours, ou n'a pas pu être annulée : {e}", "This archive is being updated, or an unfinished update couldn't be undone: {e}")))?;
        Self::read(path, password)
    }

    fn read(path: &Path, password: Option<&str>) -> Result<Self, OpenError> {
        let other = |e: String| OpenError::Other(e);
        let reader = VolumeReader::open(path).map_err(|e| other(trf!("Ouverture de l'archive : {e}", "Opening the archive: {e}")))?;
        let archive_bytes = reader.len();
        let mut zip = ZipArchive::new(reader).map_err(|_| {
            other(tr!("Ce fichier n'est pas une archive de profil valide, ou il en manque une partie. Vérifie que tous les morceaux (.001, .002…) sont dans le même dossier.", "This file isn't a valid profile archive, or part of it is missing. Check that all the parts (.001, .002…) are in the same folder.").into())
        })?;
        // Tout vient de la table finale : aucun accès aux fichiers eux-mêmes, dispersés dans l'archive.
        let names = zip.file_names().map(|n| Ok(n?.into_owned())).collect::<zip::result::ZipResult<Vec<String>>>();
        let names = names.map_err(|e| other(trf!("Archive abîmée : {e}", "Damaged archive: {e}")))?;
        let find = |name: &str| names.iter().position(|n| n.trim_start_matches(['/', '\\']).eq_ignore_ascii_case(name));
        let (index, legacy) = match (find(MANIFEST).or_else(|| find(FIRST_MANIFEST)), find(OLD_MANIFEST)) {
            (Some(i), _) => (i, false),
            (None, Some(i)) => (i, true),
            _ => return Err(other(tr!("Ce fichier zip ne contient pas de profil : son manifeste est absent.", "This zip file doesn't contain a profile: its manifest is missing.").into())),
        };
        // Dans une archive d'origine, seuls les fichiers du profil peuvent être protégés.
        let locked = (0..zip.len()).find(|&i| zip.by_index_data(i).is_ok_and(|f| f.encrypted()));
        if let Some(first) = locked {
            let Some(p) = password else { return Err(OpenError::NeedPassword) };
            let probe = if zip.by_index_data(index).is_ok_and(|f| f.encrypted()) { index } else { first };
            if read_all(&mut zip, probe, Some(p)).is_err() {
                return Err(OpenError::WrongPassword);
            }
        }
        let text = read_all(&mut zip, index, password).map_err(|e| other(trf!("Manifeste illisible : {e}", "Manifest can't be read: {e}")))?;
        let manifest = if legacy {
            old_manifest(&decode(&text))
        } else {
            serde_json::from_slice(&text).map_err(|e| other(trf!("Manifeste illisible : {e}", "Manifest can't be read: {e}")))?
        };
        let hives: Vec<String> =
            names.iter().filter(|n| is_hive(n.rsplit(['/', '\\']).next().unwrap_or(n))).map(|n| n.replace('/', "\\").to_lowercase()).collect();
        let mut items = Vec::with_capacity(zip.len());
        for (i, name) in names.iter().enumerate() {
            let file = zip.by_index_data(i).map_err(|e| other(trf!("Archive abîmée : {e}", "Damaged archive: {e}")))?;
            let Some(place) = place(name, &|n| hives.iter().any(|h| h == n)) else {
                return Err(other(trf!("Archive refusée : elle contient un chemin dangereux ({name}).", "Archive rejected: it contains an unsafe path ({name}).")));
            };
            let modified = file.last_modified().map_or(SystemTime::UNIX_EPOCH, |t| from_dos(t, manifest.utc_offset));
            let dir = file.is_dir() || name.ends_with('\\');
            items.push(Item { index: i, place, size: file.size(), modified, dir });
        }
        Ok(Self {
            path: path.to_path_buf(),
            manifest,
            encrypted: locked.is_some(),
            archive_bytes,
            files: items.iter().filter(|i| !i.dir).count() as u64,
            bytes: items.iter().map(|i| i.size).sum(),
            has_registry: items.iter().any(|i| matches!(&i.place, Place::Profile(p) if p.eq_ignore_ascii_case("NTUSER.DAT"))),
            has_extras: items.iter().any(|i| matches!(i.place, Place::Extra(..))),
            extra_folders: extra_folders(&items),
            items: Arc::new(items),
            password: password.map(Into::into),
            spins: win::spins(path),
            zip,
        })
    }

    /// Navigateurs de l'archive dont les mots de passe ne s'ouvriront pas ailleurs.
    pub fn browsers(&self) -> Vec<&'static str> {
        crate::scan::browsers(self.items.iter().filter_map(|i| if let Place::Profile(p) = &i.place { Some(p.as_str()) } else { None }))
    }

    /// Lit chaque fichier en entier et contrôle sa somme. Rend les noms abîmés.
    pub fn verify(&self, job: &Job) -> Res<Vec<String>> {
        self.verify_from(0, job)
    }

    fn verify_from(&self, first: usize, job: &Job) -> Res<Vec<String>> {
        let bad = Mutex::new(vec![]);
        self.each(&(first..self.items.len()).collect::<Vec<_>>(), if self.spins { 1 } else { 8 }, job, &|zip, i| {
            let item = &self.items[i];
            if !item.dir && let Err(e) = self.read_into(zip, item.index, &mut std::io::sink(), job) {
                bad.lock().unwrap().push(format!("{} ({e})", name_of(zip, item.index)));
            }
        })?;
        Ok(bad.into_inner().unwrap())
    }

    /// Répartit le travail sur plusieurs fils, chacun avec sa propre vue de l'archive.
    fn each(&self, list: &[usize], most: usize, job: &Job, work: &(dyn Fn(&mut ZipArchive<VolumeReader>, usize) + Sync)) -> Res<()> {
        let next = AtomicUsize::new(0);
        let workers = std::thread::available_parallelism().map_or(4, |n| n.get()).min(most);
        std::thread::scope(|scope| {
            for _ in 0..workers {
                scope.spawn(|| {
                    let mut zip = self.zip.clone();
                    while let Some(&i) = list.get(next.fetch_add(1, Relaxed)) {
                        if job.cancelled() {
                            return;
                        }
                        work(&mut zip, i);
                        job.files.fetch_add(1, Relaxed);
                    }
                });
            }
        });
        job.check()
    }

    fn read_into(&self, zip: &mut ZipArchive<VolumeReader>, index: usize, to: &mut impl Write, job: &Job) -> std::io::Result<()> {
        copy(&mut entry(zip, index, self.password.as_deref())?, to, job)
    }
}

fn name_of(zip: &mut ZipArchive<VolumeReader>, index: usize) -> String {
    zip.by_index_data(index).ok().and_then(|f| Some(f.name().ok()?.into_owned())).unwrap_or_default()
}

fn entry<'a>(zip: &'a mut ZipArchive<VolumeReader>, index: usize, password: Option<&str>) -> zip::result::ZipResult<zip::read::ZipFile<'a, VolumeReader>> {
    let locked = zip.by_index_data(index)?.encrypted();
    match password {
        Some(p) if locked => zip.by_index_decrypt(index, p.as_bytes()),
        _ => zip.by_index(index),
    }
}

fn read_all(zip: &mut ZipArchive<VolumeReader>, index: usize, password: Option<&str>) -> std::io::Result<Vec<u8>> {
    let mut data = vec![];
    entry(zip, index, password)?.read_to_end(&mut data)?;
    Ok(data)
}

/// Le manifeste d'origine peut être en UTF-8 ou en UTF-16.
pub fn decode(bytes: &[u8]) -> String {
    match bytes {
        [0xFF, 0xFE, rest @ ..] => {
            String::from_utf16_lossy(&rest.chunks_exact(2).map(|c| u16::from_le_bytes([c[0], c[1]])).collect::<Vec<_>>())
        }
        _ => String::from_utf8_lossy(bytes).into_owned(),
    }
}

fn old_manifest(xml: &str) -> Manifest {
    let get = |tag| xml_value(xml, tag).unwrap_or_default();
    Manifest {
        os: format!("Windows {}", get("OS")),
        domain: get("DomainName"),
        user: get("Username"),
        sid: get("UserSid"),
        computer: get("LocalComputerName"),
        profile_path: get("Path"),
        files: get("FileCount").parse().unwrap_or(0),
        utc_offset: local_offset(),
        legacy: true,
        ..Default::default()
    }
}

// ---------------------------------------------------------------- extraction

#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Action {
    New,
    Replace,
    Keep,
}

pub struct Step {
    pub item: usize,
    pub dest: PathBuf,
    pub action: Action,
}

pub struct Target {
    pub profile: PathBuf,
    /// Profil déjà en service : ses fichiers de registre ne sont jamais touchés.
    pub merge: bool,
    pub overwrite: bool,
    /// Range les dossiers en plus dans le profil au lieu de leur emplacement d'origine.
    pub extras_aside: bool,
}

#[derive(Default)]
pub struct Plan {
    pub steps: Vec<Step>,
    pub new: u64,
    pub replaced: u64,
    pub kept: u64,
    pub bytes: u64,
    /// Fichiers rangés à part, car leur dossier est un lien qui mène hors du profil.
    pub moved: u64,
    profile: PathBuf,
}

/// « Transferred Documents », puis « Transferred Documents (1) »…
fn aside_folder(profile: &Path) -> PathBuf {
    let base = profile.join("Transferred Documents");
    std::iter::once(base).chain((1..).map(|i| profile.join(format!("Transferred Documents ({i})")))).find(|p| p.symlink_metadata().is_err()).unwrap()
}

/// Dossier d'origine d'un élément venu d'un dossier en plus.
fn extra_folder(item: &Item) -> Option<&Path> {
    match &item.place {
        Place::Extra(origin, _) if item.dir => Some(origin),
        Place::Extra(origin, _) => Some(origin.parent().unwrap_or(origin)),
        _ => None,
    }
}

fn extra_folders(items: &[Item]) -> Vec<PathBuf> {
    // L'ordre des chemins place chaque dossier juste avant ses sous-dossiers.
    let all: BTreeSet<&Path> = items.iter().filter_map(extra_folder).filter(|p| !p.as_os_str().is_empty()).collect();
    let mut top: Vec<PathBuf> = vec![];
    for dir in all {
        if !top.last().is_some_and(|t| dir.starts_with(t)) {
            top.push(dir.into());
        }
    }
    top
}

/// Chemin réel en minuscules : un nom court (`PROGRA~1`) ou une jonction ne cache pas sa destination.
fn real_path(path: &Path) -> PathBuf {
    let real = path.ancestors().find_map(|a| Some(a.canonicalize().ok()?.join(path.strip_prefix(a).ok()?)));
    plain(&real.unwrap_or_else(|| path.into()))
}

fn plain(path: &Path) -> PathBuf {
    path.to_string_lossy().trim_start_matches(r"\\?\").to_lowercase().into()
}

/// Dossiers de Windows et des programmes, par leur chemin réel.
fn system_roots() -> Vec<PathBuf> {
    ["SystemRoot", "ProgramFiles", "ProgramFiles(x86)", "ProgramW6432", "ProgramData"]
        .iter()
        .filter_map(|name| std::env::var_os(name))
        .map(|p| real_path(Path::new(&p)))
        .collect()
}

/// Dossier du profil où va cet élément.
fn profile_folder(item: &Item) -> Option<PathBuf> {
    match &item.place {
        Place::Profile(rel) if item.dir => Some(rel.into()),
        Place::Profile(rel) => Path::new(rel).parent().map(Into::into),
        Place::Wallpaper(name) => wallpaper_path(Path::new(""), name).parent().map(Into::into),
        _ => None,
    }
}

/// Dossiers de l'archive qui, sur le disque, passent par un lien menant hors du profil.
/// Sans cela, une personne pourrait faire écrire un administrateur n'importe où en plaçant un lien dans son profil.
fn linked_outside(items: &[Item], profile: &Path) -> HashSet<PathBuf> {
    let root = real_path(profile);
    let mut known: HashMap<PathBuf, Option<bool>> = HashMap::new();
    let mut folders: HashSet<PathBuf> = items.iter().filter_map(profile_folder).collect();
    folders.retain(|folder| {
        let mut at = profile.to_path_buf();
        for part in folder {
            at.push(part);
            let leaves = known.entry(at.clone()).or_insert_with(|| Some(!plain(&at.canonicalize().ok()?).starts_with(&root)));
            match leaves {
                Some(false) => {}
                Some(true) => return true,
                None => return false, // pas encore créé, donc ses sous-dossiers non plus
            }
        }
        false
    });
    folders
}

/// Dossiers de Windows et des programmes : une archive ne doit rien pouvoir y écrire.
fn is_system(dir: &Path, roots: &[PathBuf]) -> bool {
    if let Some(share) = dir.to_string_lossy().strip_prefix(r"\\") {
        // Les partages d'administration (`C$`) mènent au disque entier d'un ordinateur, celui-ci compris.
        return share.split('\\').nth(1).is_some_and(|s| s.ends_with('$'));
    }
    let dir = real_path(dir);
    roots.iter().any(|r| dir.starts_with(r))
}

/// Dans son propre dossier, le fond d'écran ne prend jamais la place d'une image du profil.
pub fn wallpaper_path(profile: &Path, name: &str) -> PathBuf {
    profile.join("Pictures").join(tr!("Fond d'écran", "Wallpaper")).join(name)
}

/// Décide du sort de chaque fichier sans rien écrire. C'est aussi ce que montre la simulation.
pub fn plan(archive: &Archive, target: &Target, chosen: Option<&[bool]>) -> Plan {
    let aside = aside_folder(&target.profile);
    let roots = system_roots();
    let linked = linked_outside(&archive.items, &target.profile);
    let is_linked = |item: &Item| !linked.is_empty() && profile_folder(item).is_some_and(|f| linked.contains(&f));
    let mut system: HashSet<&Path> = archive.items.iter().filter_map(extra_folder).collect();
    system.retain(|dir| !target.extras_aside && is_system(dir, &roots));
    let step = |item: &Item| {
        if chosen.is_some_and(|c| !c[item.index]) {
            return None;
        }
        let profile = if is_linked(item) { &aside } else { &target.profile };
        let dest = match &item.place {
            Place::Internal => return None,
            Place::Profile(rel) if target.merge && is_hive(rel.rsplit('\\').next().unwrap_or(rel)) => return None,
            Place::Profile(rel) => profile.join(rel),
            Place::Wallpaper(name) => wallpaper_path(profile, name),
            Place::Extra(origin, rel) => {
                let taken = !item.dir && !target.overwrite && origin.exists();
                let refused = extra_folder(item).is_some_and(|dir| system.contains(dir));
                if target.extras_aside || taken || refused || origin.as_os_str().is_empty() { aside.join(rel) } else { origin.clone() }
            }
        };
        let action = match dest.symlink_metadata() {
            Err(_) => Action::New,
            Ok(_) if item.dir => Action::Keep,
            Ok(m) if m.is_dir() => Action::Keep,
            Ok(_) if matches!(item.place, Place::Wallpaper(_)) => Action::Keep,
            Ok(_) if target.overwrite => Action::Replace,
            // Les dates d'un zip sont arrondies à 2 secondes.
            Ok(m) if m.modified().is_ok_and(|t| item.modified > t + Duration::from_secs(2)) => Action::Replace,
            Ok(_) => Action::Keep,
        };
        Some(Step { item: item.index, dest, action })
    };
    // Interroger le disque pour chaque fichier est long : le travail est partagé entre plusieurs fils.
    let steps: Vec<Step> = std::thread::scope(|scope| {
        let step = &step;
        let parts = archive.items.chunks(archive.items.len() / 8 + 1);
        let threads: Vec<_> = parts.map(|part| scope.spawn(move || part.iter().filter_map(step).collect::<Vec<_>>())).collect();
        threads.into_iter().flat_map(|t| t.join().unwrap()).collect()
    });
    let mut plan = Plan { profile: target.profile.clone(), ..Default::default() };
    for Step { item, action, .. } in &steps {
        let item = &archive.items[*item];
        if !item.dir {
            match action {
                Action::New => plan.new += 1,
                Action::Replace => plan.replaced += 1,
                Action::Keep => plan.kept += 1,
            }
            if *action != Action::Keep {
                plan.bytes += item.size;
                plan.moved += is_linked(item) as u64;
            }
        }
    }
    plan.steps = steps;
    plan
}

/// Écrit les fichiers prévus. Rend le nombre d'échecs, chacun noté dans le journal.
pub fn extract(archive: &Archive, plan: &Plan, job: &Job) -> Res<usize> {
    let mut dirs = BTreeSet::new();
    let mut list = vec![];
    for (i, step) in plan.steps.iter().enumerate() {
        if archive.items[step.item].dir {
            dirs.insert(step.dest.as_path());
        } else if step.action != Action::Keep {
            dirs.extend(step.dest.parent());
            list.push(i);
        }
    }
    let failed = AtomicUsize::new(0);
    let problem = |path: &Path, e: &std::io::Error| {
        failed.fetch_add(1, Relaxed);
        job.warn(trf!("Non restauré : {} ({e})", "Not restored: {} ({e})", path.display()));
    };
    for dir in dirs {
        if let Err(e) = std::fs::create_dir_all(dir) {
            problem(dir, &e);
        }
    }
    // Deux fils sur un disque dur : l'un écrit pendant que l'antivirus examine le fichier de l'autre.
    let spins = archive.spins || plan.steps.first().is_some_and(|s| win::spins(&s.dest));
    let (root, system) = (real_path(&plan.profile), system_roots());
    archive.each(&list, if spins { 2 } else { 8 }, job, &|zip, i| {
        let step = &plan.steps[i];
        let item = &archive.items[step.item];
        if i % 64 == 0 {
            job.current(&step.dest.to_string_lossy());
        }
        // Écrit à côté puis renomme : un fichier existant n'est jamais laissé à moitié écrit.
        // Le nom provisoire est court : ajouté au vrai nom, il dépasserait parfois les 255 caractères permis.
        let temp = step.dest.with_file_name(format!("~{}.owtmp", item.index));
        let mut run = || -> std::io::Result<()> {
            // Toujours un fichier neuf : un lien laissé sous ce nom ferait vider un autre fichier.
            let _ = std::fs::remove_file(&temp);
            let mut file = File::create_new(&temp)?;
            // Un lien a pu être posé depuis la simulation : seul le fichier ouvert dit où il est vraiment.
            let real = win::real_path_of(&file).map(|p| plain(&p));
            let allowed = |p: PathBuf| if step.dest.starts_with(&plan.profile) { p.starts_with(&root) } else { !system.iter().any(|s| p.starts_with(s)) };
            if !real.is_some_and(allowed) {
                return Err(std::io::Error::other(tr!("ce dossier est un lien qui mène ailleurs", "this folder is a link that leads elsewhere")));
            }
            archive.read_into(zip, item.index, &mut file, job)?;
            file.set_modified(item.modified)?;
            drop(file);
            if step.action == Action::Replace {
                win::set_attributes(&step.dest, 0x80); // lecture seule ou caché bloquerait le remplacement
            }
            std::fs::rename(&temp, &step.dest)
        };
        if let Err(e) = run() {
            let _ = std::fs::remove_file(&temp);
            if !job.cancelled() {
                problem(&step.dest, &e);
            }
        }
    })?;
    Ok(failed.into_inner())
}
