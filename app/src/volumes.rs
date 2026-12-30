//! Un seul flux réparti sur un ou plusieurs fichiers (`x.zip`, ou `x.zip.001`, `x.zip.002`…).

use std::fs::File;
use std::io::{self, Read, Seek, SeekFrom, Write};
use std::os::windows::fs::FileExt;
use std::path::{Path, PathBuf};
use std::sync::Arc;

/// 4 Gio moins 1 Mio : la plus grande taille qui tient sur une clé FAT32, avec une marge.
pub const VOLUME_SIZE: u64 = 4_293_918_720;

fn suffixed(base: &Path, suffix: &str) -> PathBuf {
    let mut name = base.as_os_str().to_owned();
    name.push(suffix);
    name.into()
}

fn volume_path(base: &Path, index: usize) -> PathBuf {
    suffixed(base, &format!(".{:03}", index + 1))
}

/// Chemin de l'archive sans son numéro de volume.
pub fn base_path(path: &Path) -> PathBuf {
    let text = path.to_string_lossy();
    match text.rsplit_once('.') {
        Some((base, n)) if n.len() == 3 && n.bytes().all(|b| b.is_ascii_digit()) => PathBuf::from(base),
        _ => path.to_path_buf(),
    }
}

/// Fichiers existants d'une archive : le fichier seul, ou ses volumes dans l'ordre.
pub fn existing(path: &Path) -> Vec<PathBuf> {
    let base = base_path(path);
    if base.is_file() {
        return vec![base];
    }
    (0..).map(|i| volume_path(&base, i)).take_while(|p| p.is_file()).collect()
}

fn seek_to(pos: u64, len: u64, target: SeekFrom) -> io::Result<u64> {
    let next = match target {
        SeekFrom::Start(n) => Some(n),
        SeekFrom::End(n) => len.checked_add_signed(n),
        SeekFrom::Current(n) => pos.checked_add_signed(n),
    };
    next.ok_or_else(|| io::ErrorKind::InvalidInput.into())
}

/// Écrit dans des fichiers `.part`, renommés seulement par `commit` ; sinon ils sont supprimés.
pub struct VolumeWriter {
    base: PathBuf,
    volume: Option<u64>,
    files: Vec<File>,
    pos: u64,
    len: u64,
    committed: bool,
}

impl VolumeWriter {
    pub fn create(base: &Path, volume: Option<u64>) -> io::Result<Self> {
        let mut w = Self { base: base.to_path_buf(), volume, files: vec![], pos: 0, len: 0, committed: false };
        // Les restes d'une sauvegarde interrompue se mêleraient aux nouveaux morceaux à la relecture.
        loop {
            let old = existing(&w.part_base());
            if old.is_empty() {
                break;
            }
            old.iter().try_for_each(std::fs::remove_file)?;
        }
        w.add_file()?;
        Ok(w)
    }

    fn named(&self, base: &Path, index: usize) -> PathBuf {
        if self.volume.is_some() { volume_path(base, index) } else { base.to_path_buf() }
    }

    /// Archive pas encore validée, à ouvrir comme une autre pour la vérifier.
    pub fn part_base(&self) -> PathBuf {
        suffixed(&self.base, ".part")
    }

    fn part(&self, index: usize) -> PathBuf {
        self.named(&self.part_base(), index)
    }

    fn add_file(&mut self) -> io::Result<()> {
        self.files.push(File::create(self.part(self.files.len()))?);
        Ok(())
    }

    pub fn len(&self) -> u64 {
        self.len
    }

    pub fn sync(&self) -> io::Result<()> {
        self.files.iter().try_for_each(File::sync_all)
    }

    /// Met l'archive finie à sa place, et enlève l'ancienne seulement à ce moment-là.
    pub fn commit(mut self) -> io::Result<Vec<PathBuf>> {
        let count = self.files.len();
        self.files.clear();
        let old = existing(&self.base);
        let done: Vec<PathBuf> = (0..count).map(|i| self.named(&self.base, i)).collect();
        for (i, target) in done.iter().enumerate() {
            std::fs::rename(self.part(i), target)?;
        }
        for path in old.iter().filter(|p| !done.contains(p)) {
            std::fs::remove_file(path)?;
        }
        self.committed = true;
        Ok(done)
    }
}

impl Drop for VolumeWriter {
    fn drop(&mut self) {
        if !self.committed {
            let count = self.files.len();
            self.files.clear();
            for i in 0..count {
                let _ = std::fs::remove_file(self.part(i));
            }
        }
    }
}

impl Write for VolumeWriter {
    fn write(&mut self, buf: &[u8]) -> io::Result<usize> {
        let volume = self.volume.unwrap_or(u64::MAX);
        let (index, at) = ((self.pos / volume) as usize, self.pos % volume);
        while self.files.len() <= index {
            self.add_file()?;
        }
        let room = (volume - at).min(buf.len() as u64) as usize;
        let n = self.files[index].seek_write(&buf[..room], at)?;
        self.pos += n as u64;
        self.len = self.len.max(self.pos);
        Ok(n)
    }

    fn flush(&mut self) -> io::Result<()> {
        Ok(())
    }
}

impl Seek for VolumeWriter {
    fn seek(&mut self, target: SeekFrom) -> io::Result<u64> {
        self.pos = seek_to(self.pos, self.len, target)?;
        Ok(self.pos)
    }
}

/// Lecture avec tampon ; les copies partagent les mêmes fichiers et servent chacune à un fil.
#[derive(Clone)]
pub struct VolumeReader {
    files: Arc<Vec<(File, u64)>>,
    len: u64,
    pos: u64,
    buffer: Vec<u8>,
    buffer_at: u64,
}

impl VolumeReader {
    pub fn open(path: &Path) -> io::Result<Self> {
        let mut files = vec![];
        for p in existing(path) {
            let file = File::open(p)?;
            let len = file.metadata()?.len();
            files.push((file, len));
        }
        if files.is_empty() {
            return Err(io::Error::new(io::ErrorKind::NotFound, tr!("fichier introuvable", "file not found")));
        }
        let len = files.iter().map(|f| f.1).sum();
        Ok(Self { files: Arc::new(files), len, pos: 0, buffer: vec![], buffer_at: 0 })
    }

    pub fn len(&self) -> u64 {
        self.len
    }

    fn read_direct(&self, buf: &mut [u8]) -> io::Result<usize> {
        let mut at = self.pos;
        for (file, len) in self.files.iter() {
            if at < *len {
                let room = (len - at).min(buf.len() as u64) as usize;
                return file.seek_read(&mut buf[..room], at);
            }
            at -= len;
        }
        Ok(0)
    }
}

impl Read for VolumeReader {
    fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
        let inside = self.pos.checked_sub(self.buffer_at).is_some_and(|o| o < self.buffer.len() as u64);
        if !inside {
            if buf.len() >= 1 << 16 {
                let n = self.read_direct(buf)?;
                self.pos += n as u64;
                return Ok(n);
            }
            let mut buffer = std::mem::take(&mut self.buffer);
            buffer.resize(1 << 16, 0);
            let n = self.read_direct(&mut buffer)?;
            buffer.truncate(n);
            self.buffer = buffer;
            self.buffer_at = self.pos;
        }
        let from = (self.pos - self.buffer_at) as usize;
        let n = (self.buffer.len() - from).min(buf.len());
        buf[..n].copy_from_slice(&self.buffer[from..from + n]);
        self.pos += n as u64;
        Ok(n)
    }
}

impl Seek for VolumeReader {
    fn seek(&mut self, target: SeekFrom) -> io::Result<u64> {
        self.pos = seek_to(self.pos, self.len, target)?;
        Ok(self.pos)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stream_spans_files() {
        let dir = std::env::temp_dir().join(format!("pe-vol-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let base = dir.join("a.trans.zip");
        std::fs::write(&base, "ancienne").unwrap();
        let data: Vec<u8> = (0..200_000u32).map(|i| (i % 251) as u8).collect();

        for rest in ["a.trans.zip.part", "a.trans.zip.part.001", "a.trans.zip.part.002"] {
            std::fs::write(dir.join(rest), "reste").unwrap();
        }
        let mut w = VolumeWriter::create(&base, Some(70_000)).unwrap();
        assert_eq!(existing(&w.part_base()).len(), 1, "les restes ont disparu");
        w.write_all(&data).unwrap();
        w.seek(SeekFrom::Start(69_999)).unwrap();
        w.write_all(&[1, 2, 3]).unwrap();
        assert_eq!(w.len(), 200_000);
        assert!(base.is_file(), "l'ancienne archive reste jusqu'à la fin");
        assert_eq!(w.commit().unwrap().len(), 3);
        assert!(!base.exists());

        let mut r = VolumeReader::open(&dir.join("a.trans.zip.001")).unwrap();
        let mut back = vec![];
        r.read_to_end(&mut back).unwrap();
        let mut expected = data;
        expected[69_999..70_002].copy_from_slice(&[1, 2, 3]);
        assert!(back == expected);

        drop(VolumeWriter::create(&dir.join("b.zip"), None).unwrap());
        assert!(!dir.join("b.zip.part").exists(), "rien ne reste après une annulation");
        std::fs::remove_dir_all(dir).unwrap();
    }
}
