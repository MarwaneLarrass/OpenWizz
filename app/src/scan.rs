//! Recherche des profils et inventaire de leurs fichiers.

use crate::job::Job;
use crate::settings::{Settings, parse_include};
use crate::win;
use std::collections::HashMap;
use std::os::windows::fs::MetadataExt;
use std::path::{Path, PathBuf};
use std::sync::atomic::Ordering::Relaxed;
use std::sync::{Condvar, Mutex};
use std::time::SystemTime;

const REPARSE_POINT: u32 = 0x400;
/// Fichier dont le contenu n'est que dans le nuage : le lire le téléchargerait.
const ONLINE_ONLY: u32 = 0x40_0000 | 0x4_0000 | 0x1000;
/// Dossiers que Windows et les navigateurs reconstruisent seuls.
const CACHES: [&str; 14] = [
    r"appdata\local\temp",
    r"appdata\local\crashdumps",
    r"appdata\local\d3dscache",
    r"appdata\local\microsoft\windows\inetcache",
    r"appdata\local\microsoft\windows\temporary internet files",
    r"appdata\local\microsoft\windows\wer",
    r"appdata\local\microsoft\windows\explorer",
    r"appdata\local\nvidia\dxcache",
    r"appdata\local\nvidia\glcache",
    r"appdata\local\amd\dxcache",
    r"appdata\local\npm-cache",
    r"appdata\local\pip\cache",
    r"appdata\local\packages\*\tempstate",
    r"appdata\local\packages\*\ac\inetcache",
];
/// Noms de cache dans les profils de Chrome, Edge, Firefox et des applications Electron.
const CACHE_NAMES: [&str; 6] = ["cache", "code cache", "gpucache", "cache2", "shadercache", "dawncache"];

// ---------------------------------------------------------------- profils

#[derive(Clone)]
pub struct Profile {
    pub domain: String,
    pub user: String,
    pub sid: Option<String>,
    pub path: PathBuf,
    /// Reconnu par Windows comme le profil d'un compte.
    pub assigned: bool,
    pub loaded: bool,
    pub last_used: Option<SystemTime>,
}

impl Profile {
    /// Profil choisi à la main, qui doit contenir `NTUSER.DAT`.
    pub fn from_folder(path: &Path) -> Result<Self, String> {
        let known = list_profiles().into_iter().find(|p| same_path(&p.path, path));
        if let Some(p) = known {
            return Ok(p);
        }
        match path.join("NTUSER.DAT").symlink_metadata() {
            Ok(_) => Ok(Self::unassigned(path.to_path_buf())),
            Err(e) if e.kind() == std::io::ErrorKind::PermissionDenied => {
                Err(tr!("Ce dossier appartient à un autre compte. Relance l'application en administrateur pour l'ouvrir.", "This folder belongs to another account. Restart the app as administrator to open it.").into())
            }
            Err(_) => Err(tr!("Ce dossier n'est pas un profil Windows : il ne contient pas de fichier NTUSER.DAT.", "This folder isn't a Windows profile: it has no NTUSER.DAT file.").into()),
        }
    }

    fn unassigned(path: PathBuf) -> Self {
        let user = path.file_name().unwrap_or_default().to_string_lossy().split('.').next().unwrap_or_default().to_string();
        Self { domain: String::new(), user, sid: None, last_used: last_used(&path), path, assigned: false, loaded: false }
    }
}

pub fn same_path(a: &Path, b: &Path) -> bool {
    let norm = |p: &Path| p.to_string_lossy().trim_end_matches('\\').to_lowercase();
    norm(a) == norm(b)
}

fn last_used(path: &Path) -> Option<SystemTime> {
    path.join("NTUSER.DAT").symlink_metadata().ok()?.modified().ok()
}

pub fn list_profiles() -> Vec<Profile> {
    let mut list: Vec<Profile> = win::known_profiles()
        .into_iter()
        .filter(|k| k.path.is_dir())
        .map(|k| {
            let (domain, user) = win::account_of(&k.sid).unwrap_or_else(|| (String::new(), k.sid.clone()));
            Profile { domain, user, last_used: last_used(&k.path), sid: Some(k.sid), path: k.path, assigned: true, loaded: k.loaded }
        })
        .collect();
    for dir in std::fs::read_dir(win::profiles_directory()).into_iter().flatten().flatten() {
        let name = dir.file_name().to_string_lossy().to_lowercase();
        let is_link = dir.metadata().is_ok_and(|m| m.file_attributes() & REPARSE_POINT != 0);
        let path = dir.path();
        if !is_link
            && !["all users", "default user", "default"].contains(&name.as_str())
            && path.join("NTUSER.DAT").symlink_metadata().is_ok()
            && !list.iter().any(|p| same_path(&p.path, &path))
        {
            list.push(Profile::unassigned(path));
        }
    }
    list.sort_by(|a, b| b.assigned.cmp(&a.assigned).then(b.last_used.cmp(&a.last_used)));
    list
}

// ---------------------------------------------------------------- inventaire

pub struct Entry {
    /// Indice dans `Inventory::roots`.
    pub root: u16,
    /// Chemin relatif à la racine.
    pub rel: Box<str>,
    pub size: u64,
    pub modified: SystemTime,
    pub dir: bool,
}

/// Un dossier lu : le profil (préfixe vide) ou un dossier en plus.
pub struct Root {
    pub path: PathBuf,
    pub prefix: String,
    types: Vec<String>,
}

#[derive(Default)]
pub struct Inventory {
    pub roots: Vec<Root>,
    pub entries: Vec<Entry>,
    pub online_only: u64,
    pub caches_skipped: u64,
    pub unreadable: Vec<String>,
}

impl Inventory {
    pub fn bytes(&self) -> u64 {
        self.entries.iter().map(|e| e.size).sum()
    }
}

struct Filter {
    folders: Vec<String>,
    types: Vec<String>,
    caches: bool,
}

pub fn extension(name: &str) -> String {
    let file = name.rsplit(['\\', '/']).next().unwrap_or(name);
    file.rfind('.').map_or(String::new(), |at| file[at..].to_lowercase())
}

fn is_cache(rel: &str) -> bool {
    let matches = |pattern: &str| match pattern.split_once('*') {
        None => rel == pattern,
        Some((start, end)) => {
            rel.strip_prefix(start).and_then(|r| r.strip_suffix(end)).is_some_and(|middle| !middle.is_empty() && !middle.contains('\\'))
        }
    };
    CACHES.iter().any(|c| matches(c))
        || (rel.starts_with(r"appdata\") && CACHE_NAMES.contains(&rel.rsplit('\\').next().unwrap_or("")))
}

/// Parcourt le profil et les dossiers en plus, sur plusieurs fils. `map` place la lecture dans le cliché du disque.
pub fn inventory(profile: &Path, settings: &Settings, excluded: &[String], map: &(dyn Fn(&Path) -> PathBuf + Sync), job: &Job) -> Result<Inventory, String> {
    let mut roots = vec![Root { path: map(profile), prefix: String::new(), types: vec![] }];
    let mut missing = vec![];
    for text in &settings.include {
        let (path, types) = parse_include(text);
        if path.is_dir() {
            roots.push(Root { prefix: crate::archive::extra_prefix(&path), path: map(&path), types });
        } else {
            missing.push(trf!("Dossier en plus introuvable : {}", "Extra folder not found: {}", path.display()));
        }
    }
    let filter = Filter {
        folders: settings.exclude_folders.iter().chain(excluded).map(|f| f.trim_matches('\\').to_lowercase()).collect(),
        types: settings.exclude_types.clone(),
        caches: settings.skip_caches,
    };

    // Pile de dossiers partagée ; `busy` compte les fils qui peuvent encore en ajouter.
    type Queue = (Vec<(u16, String, bool)>, usize);
    let queue: Mutex<Queue> = Mutex::new(((0..roots.len()).map(|i| (i as u16, String::new(), false)).collect(), 0));
    let wake = Condvar::new();
    let found = Mutex::new(Inventory { unreadable: missing, ..Default::default() });
    let workers = std::thread::available_parallelism().map_or(4, |n| n.get()).clamp(2, 8);
    std::thread::scope(|scope| {
        for _ in 0..workers {
            scope.spawn(|| {
                let mut mine = Inventory::default();
                loop {
                    let mut q = queue.lock().unwrap();
                    let next = loop {
                        if job.cancelled() {
                            break None;
                        }
                        if let Some(dir) = q.0.pop() {
                            q.1 += 1;
                            break Some(dir);
                        }
                        if q.1 == 0 {
                            break None;
                        }
                        q = wake.wait(q).unwrap();
                    };
                    drop(q);
                    let Some((root, rel, in_cache)) = next else {
                        wake.notify_all();
                        break;
                    };
                    let subdirs = read_folder(&roots[root as usize], root, &rel, in_cache, &filter, &mut mine, job);
                    let mut q = queue.lock().unwrap();
                    q.0.extend(subdirs);
                    q.1 -= 1;
                    drop(q);
                    wake.notify_all();
                }
                let mut all = found.lock().unwrap();
                all.entries.append(&mut mine.entries);
                all.unreadable.append(&mut mine.unreadable);
                all.online_only += mine.online_only;
                all.caches_skipped += mine.caches_skipped;
            });
        }
    });
    job.check()?;
    let mut all = found.into_inner().unwrap();
    all.entries.sort_unstable_by(|a, b| (a.root, &a.rel).cmp(&(b.root, &b.rel)));
    all.roots = roots;
    Ok(all)
}

/// Lit un dossier et rend ses sous-dossiers. Un dossier de cache est parcouru seulement pour compter sa taille.
fn read_folder(root: &Root, index: u16, rel: &str, in_cache: bool, filter: &Filter, out: &mut Inventory, job: &Job) -> Vec<(u16, String, bool)> {
    let mut subdirs = vec![];
    let dir = if rel.is_empty() { root.path.clone() } else { root.path.join(rel) };
    let items = match std::fs::read_dir(&dir) {
        Ok(items) => items,
        Err(e) => {
            if !in_cache {
                out.unreadable.push(trf!("Dossier illisible : {} ({e})", "Folder can't be read: {} ({e})", if rel.is_empty() { &root.prefix } else { rel }));
            }
            return subdirs;
        }
    };
    for item in items {
        // `DirEntry::metadata` réutilise les données de la liste : aucun accès disque de plus.
        let (item, meta) = match item.and_then(|i| i.metadata().map(|m| (i, m))) {
            Ok(both) => both,
            // Un disque abîmé rend la même erreur sans fin : la lecture de ce dossier s'arrête là.
            Err(e) => {
                if !in_cache {
                    out.unreadable.push(trf!("Dossier lu en partie seulement : {} ({e})", "Folder only partly read: {} ({e})", if rel.is_empty() { &root.prefix } else { rel }));
                }
                break;
            }
        };
        let attributes = meta.file_attributes();
        if attributes & REPARSE_POINT != 0 && (meta.is_symlink() || !win::is_cloud(&item.path())) {
            continue;
        }
        let Some(name) = item.file_name().to_str().map(str::to_owned) else {
            out.unreadable.push(trf!("Nom de fichier invalide dans : {rel}", "Invalid file name in: {rel}"));
            continue;
        };
        // Windows efface ces points et ces espaces en ouvrant : « ... » mènerait au dossier lui-même, sans fin.
        if name.ends_with(['.', ' ']) {
            out.unreadable.push(trf!("Nom que Windows ne sait pas rouvrir : {rel}\\{name}", "Name that Windows can't reopen: {rel}\\{name}"));
            continue;
        }
        let path = if rel.is_empty() { name } else { format!("{rel}\\{name}") };
        let modified = meta.modified().unwrap_or(SystemTime::UNIX_EPOCH);
        if meta.is_dir() {
            let lower = path.to_lowercase();
            let profile = index == 0;
            if profile && filter.folders.contains(&lower) {
                continue;
            }
            let cache = in_cache || (profile && filter.caches && is_cache(&lower));
            if !cache && root.types.is_empty() {
                out.entries.push(Entry { root: index, rel: path.as_str().into(), size: 0, modified, dir: true });
            }
            subdirs.push((index, path, cache));
        } else if in_cache {
            out.caches_skipped += meta.len();
        } else {
            let ext = extension(&path);
            let kept = if index == 0 { !filter.types.contains(&ext) } else { root.types.is_empty() || root.types.contains(&ext) };
            if !kept {
                continue;
            }
            if attributes & ONLINE_ONLY != 0 {
                out.online_only += 1;
                continue;
            }
            job.files.fetch_add(1, Relaxed);
            job.done.fetch_add(meta.len(), Relaxed);
            out.entries.push(Entry { root: index, rel: path.into(), size: meta.len(), modified, dir: false });
        }
    }
    subdirs
}

// ---------------------------------------------------------------- analyse

/// Types de fichiers, dans l'ordre des couleurs de l'interface.
pub fn kinds() -> [&'static str; 8] {
    ["Images", tr!("Vidéos", "Videos"), tr!("Musique", "Music"), "Documents", "Archives", tr!("Courrier", "Mail"), tr!("Programmes", "Programs"), tr!("Autres", "Other")]
}

/// Contenu d'un dossier, ou de plusieurs réunis.
#[derive(Clone, Default)]
pub struct Share {
    pub name: String,
    pub bytes: u64,
    pub files: u64,
    /// Octets par type, dans l'ordre de `kinds`.
    pub kinds: [u64; 8],
    /// Octets déjà compressés, qui ne se réduiront plus.
    stored: u64,
}

impl Share {
    /// Taille probable de l'archive : les données ordinaires se réduisent environ de moitié.
    pub fn estimate(&self, compressed: bool) -> u64 {
        if compressed { self.stored + (self.bytes - self.stored) / 2 } else { self.bytes }
    }
}

#[derive(Default)]
pub struct Analysis {
    pub folders: Vec<Share>,
    pub biggest: Vec<(String, u64)>,
    pub caches: u64,
    pub online_only: u64,
    pub unreadable: usize,
    /// Dossiers comme « Documents » que la personne a déplacés sur un autre disque.
    pub outside: Vec<PathBuf>,
}

impl Analysis {
    /// Total des dossiers gardés.
    pub fn kept(&self, excluded: &[String]) -> Share {
        let mut sum = Share::default();
        for f in self.folders.iter().filter(|f| !excluded.contains(&f.name)) {
            sum.bytes += f.bytes;
            sum.files += f.files;
            sum.stored += f.stored;
            sum.kinds.iter_mut().zip(f.kinds).for_each(|(a, b)| *a += b);
        }
        sum
    }
}

pub fn already_compressed(ext: &str) -> bool {
    matches!(
        ext,
        ".jpg" | ".jpeg" | ".png" | ".gif" | ".webp" | ".heic" | ".mp3" | ".m4a" | ".aac" | ".ogg" | ".opus" | ".flac" | ".mp4" | ".mkv"
            | ".mov" | ".avi" | ".webm" | ".m4v" | ".wmv" | ".zip" | ".7z" | ".rar" | ".gz" | ".xz" | ".zst" | ".cab" | ".docx" | ".xlsx"
            | ".pptx" | ".msix" | ".jar" | ".apk"
    )
}

/// Indice dans `kinds`.
fn kind(ext: &str) -> usize {
    match ext {
        ".jpg" | ".jpeg" | ".png" | ".gif" | ".webp" | ".heic" | ".bmp" | ".tif" | ".tiff" | ".raw" | ".cr2" | ".nef" | ".psd" | ".svg" => 0,
        ".mp4" | ".mkv" | ".mov" | ".avi" | ".webm" | ".m4v" | ".wmv" | ".mpg" => 1,
        ".mp3" | ".m4a" | ".m4p" | ".aac" | ".ogg" | ".opus" | ".flac" | ".wav" | ".wma" => 2,
        ".doc" | ".docx" | ".xls" | ".xlsx" | ".ppt" | ".pptx" | ".pdf" | ".txt" | ".rtf" | ".odt" | ".ods" | ".csv" | ".md" | ".one" => 3,
        ".zip" | ".7z" | ".rar" | ".gz" | ".xz" | ".zst" | ".iso" | ".cab" => 4,
        ".pst" | ".ost" | ".eml" | ".msg" | ".mbox" => 5,
        ".exe" | ".dll" | ".msi" | ".sys" | ".node" | ".msix" => 6,
        _ => 7,
    }
}

pub fn analyse(profile: &Path, settings: &Settings, job: &Job) -> Result<Analysis, String> {
    let inv = inventory(profile, settings, &[], &|p: &Path| p.to_path_buf(), job)?;
    let known = win::known_profiles().into_iter().find(|k| k.loaded && same_path(&k.path, profile));
    let mut folders: HashMap<&str, Share> = HashMap::new();
    let mut files: Vec<(&str, u64)> = vec![];
    for e in &inv.entries {
        let top = match (e.root, e.rel.split_once('\\')) {
            (0, Some((top, _))) => top,
            (0, None) if e.dir => &e.rel,
            (0, None) => "",
            _ => "+",
        };
        let share = folders.entry(top).or_insert_with(|| Share { name: top.into(), ..Default::default() });
        if e.dir {
            continue;
        }
        let ext = extension(&e.rel);
        share.bytes += e.size;
        share.files += 1;
        share.kinds[kind(&ext)] += e.size;
        if already_compressed(&ext) {
            share.stored += e.size;
        }
        files.push((&e.rel, e.size));
    }
    files.sort_unstable_by_key(|f| std::cmp::Reverse(f.1));
    let mut folders: Vec<Share> = folders.into_values().collect();
    folders.sort_by_key(|s| std::cmp::Reverse(s.bytes));
    Ok(Analysis {
        folders,
        biggest: files.iter().take(8).map(|f| (f.0.to_string(), f.1)).collect(),
        caches: inv.caches_skipped,
        online_only: inv.online_only,
        unreadable: inv.unreadable.len(),
        outside: known.map_or(vec![], |k| win::folders_outside(&k.sid, &k.path)),
    })
}

/// Nom d'un dossier connu de Windows, dans la langue choisie.
pub fn folder_label(name: &str) -> &str {
    match name {
        "AppData" => tr!("Réglages des applications", "App settings"),
        "" => tr!("Réglages Windows du profil", "Profile's Windows settings"),
        "+" => tr!("Dossiers en plus", "Extra folders"),
        // Windows range ses dossiers sous leur nom anglais.
        _ if crate::lang::english() => name,
        "Desktop" => "Bureau",
        "Documents" => "Documents",
        "Downloads" => "Téléchargements",
        "Pictures" => "Images",
        "Music" => "Musique",
        "Videos" => "Vidéos",
        "Favorites" => "Favoris",
        "Links" => "Liens",
        "Contacts" => "Contacts",
        "Searches" => "Recherches",
        "Saved Games" => "Parties enregistrées",
        "3D Objects" => "Objets 3D",
        other => other,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn caches_are_recognised() {
        assert!(is_cache(r"appdata\local\temp"));
        assert!(is_cache(r"appdata\local\packages\app_x\tempstate"));
        assert!(!is_cache(r"appdata\local\packages\a\b\tempstate"));
        assert!(is_cache(r"appdata\local\google\chrome\user data\default\code cache"));
        assert!(!is_cache(r"documents\cache"));
    }
}
