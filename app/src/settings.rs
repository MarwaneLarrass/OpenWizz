//! Réglages et historique, gardés dans %APPDATA%, et lecture des anciens fichiers `.config`.

use crate::lang::Lang;
use serde::{Deserialize, Serialize};
use std::path::{Path, PathBuf};

#[derive(Clone, Copy, PartialEq, Serialize, Deserialize)]
pub enum Compression {
    None,
    Fast,
    Normal,
    Max,
}

impl Compression {
    pub fn all() -> [(Self, &'static str); 4] {
        [(Self::None, tr!("Aucune", "None")), (Self::Fast, tr!("Rapide", "Fast")), (Self::Normal, tr!("Normale", "Normal")), (Self::Max, tr!("Maximale", "Maximum"))]
    }

    pub fn level(self) -> Option<i64> {
        match self {
            Self::None => None,
            Self::Fast => Some(1),
            Self::Normal => Some(6),
            Self::Max => Some(9),
        }
    }
}

/// Ce que la sauvegarde laisse de côté, en plus des choix faits dans les réglages.
#[derive(Clone, Copy, PartialEq, Debug, Default, Serialize, Deserialize, clap::ValueEnum)]
pub enum Preset {
    #[default]
    Standard,
    #[value(alias = "bureautique")]
    Office,
    #[value(alias = "developpeur")]
    Developer,
    #[value(alias = "complet")]
    Full,
}

impl Preset {
    /// Nom affiché et explication.
    pub fn all() -> [(Self, &'static str, &'static str); 4] {
        [
            (Self::Standard, "Standard", tr!("Tout le profil, sauf les caches.", "The whole profile, except caches.")),
            (Self::Office, tr!("Bureautique", "Office"), tr!("Sans les caches, les jeux et leurs parties enregistrées, les machines virtuelles, les outils de développement et les dossiers de compilation.", "Without caches, games and their saves, virtual machines, development tools and build folders.")),
            (Self::Developer, tr!("Développeur", "Developer"), tr!("Garde .gitconfig, .ssh, les extensions de VS Code et les réglages des terminaux. Sans les caches ni les dossiers de compilation des projets (node_modules, target, bin, obj).", "Keeps .gitconfig, .ssh, VS Code extensions and terminal settings. Without caches or project build folders (node_modules, target, bin, obj).")),
            (Self::Full, tr!("Complet", "Full"), tr!("Tout, même les caches. Seuls les fichiers temporaires de Windows restent.", "Everything, even caches. Only Windows temporary files are left out.")),
        ]
    }

    pub fn skips_caches(self) -> bool {
        self != Self::Full
    }

    pub fn skips_builds(self) -> bool {
        matches!(self, Self::Office | Self::Developer)
    }

    /// Dossiers laissés de côté, relatifs au profil.
    pub fn folders(self) -> &'static [&'static str] {
        match self {
            Self::Standard | Self::Developer => &[],
            Self::Office => &[
                r".android", r".cargo", r".docker", r".gradle", r".m2", r".npm", r".nuget", r".rustup",
                r"virtualbox vms", r"virtual machines", r"documents\virtual machines", r"appdata\local\docker",
                r"saved games", r"documents\my games", r"appdata\roaming\.minecraft", r"appdata\local\roblox",
                r"appdata\local\epicgameslauncher", r"appdata\local\steam",
            ],
            Self::Full => &[
                r"appdata\local\temp", r"appdata\local\crashdumps", r"appdata\local\microsoft\windows\wer",
                r"appdata\local\microsoft\windows\inetcache", r"appdata\local\microsoft\windows\temporary internet files",
            ],
        }
    }

    /// Types de fichiers laissés de côté : les disques des machines virtuelles.
    pub fn types(self) -> &'static [&'static str] {
        if self == Self::Office { &[".vdi", ".vmdk", ".vhd", ".vhdx", ".qcow2", ".ova"] } else { &[] }
    }
}

#[derive(Clone, Serialize, Deserialize)]
pub struct HistoryEntry {
    pub when: u64,
    pub action: String,
    pub detail: String,
    pub path: Option<PathBuf>,
    pub seconds: u64,
    pub ok: bool,
    pub log: String,
}

#[derive(Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct Settings {
    /// Dossiers en plus : `C:\Data` ou `C:\Data\*.pdf*.docx`.
    pub include: Vec<String>,
    /// Dossiers exclus, relatifs au profil.
    pub exclude_folders: Vec<String>,
    /// Types exclus, comme `.mp3`.
    pub exclude_types: Vec<String>,
    pub skip_caches: bool,
    pub preset: Preset,
    /// Ajoute la liste des applications, faite par `winget`.
    pub take_apps: bool,
    pub take_wifi: bool,
    /// Lecteurs réseau, imprimantes, polices et alimentation.
    pub take_devices: bool,
    pub compression: Compression,
    pub split: bool,
    pub verify: bool,
    /// Range les dossiers en plus dans « Transferred Documents » au lieu de leur emplacement d'origine.
    pub no_restore: bool,
    pub overwrite: bool,
    pub domain: String,
    pub dark: bool,
    /// Rien : la langue de Windows.
    pub language: Option<Lang>,
    pub history: Vec<HistoryEntry>,
}

impl Default for Settings {
    fn default() -> Self {
        Self {
            include: vec![],
            exclude_folders: vec![],
            exclude_types: vec![],
            skip_caches: true,
            preset: Preset::Standard,
            // Les essais automatiques n'attendent pas winget.
            take_apps: !cfg!(test),
            // Leurs mots de passe seraient lisibles dans une archive sans protection : à cocher soi-même.
            take_wifi: false,
            take_devices: true,
            compression: Compression::Normal,
            split: false,
            verify: true,
            no_restore: false,
            overwrite: false,
            domain: String::new(),
            dark: false,
            language: None,
            history: vec![],
        }
    }
}

fn file(app: &str) -> PathBuf {
    // Les essais automatiques ne doivent pas toucher aux vrais réglages.
    let appdata = std::env::var_os("APPDATA").filter(|_| !cfg!(test));
    let base = appdata.map_or_else(std::env::temp_dir, PathBuf::from);
    base.join(app).join("reglages.json")
}

impl Settings {
    pub fn load() -> Self {
        // Au premier lancement, reprend les réglages enregistrés sous l'ancien nom.
        let read = |app| serde_json::from_slice(&std::fs::read(file(app)).ok()?).ok();
        read(crate::APP).or_else(|| read("Profil Express")).unwrap_or_default()
    }

    pub fn save(&self) -> std::io::Result<()> {
        let path = file(crate::APP);
        std::fs::create_dir_all(path.parent().unwrap())?;
        let tmp = path.with_extension("tmp");
        std::fs::write(&tmp, serde_json::to_vec_pretty(self)?)?;
        std::fs::rename(tmp, path)
    }

    pub fn remember(&mut self, mut entry: HistoryEntry) {
        // Un journal énorme alourdirait chaque enregistrement des réglages.
        entry.log.truncate(entry.log.floor_char_boundary(200_000));
        self.history.insert(0, entry);
        self.history.truncate(100);
    }

    /// Reprend les réglages d'un ancien fichier `.config` ; seules les balises présentes comptent.
    pub fn import(&mut self, xml: &str) -> Result<(), String> {
        let xml = strip_comments(xml);
        if !xml.contains("<Parameters") {
            return Err(tr!("Ce fichier n'est pas un fichier de réglages de l'ancienne application.", "This isn't a settings file from the previous app.").into());
        }
        let flag = |name| xml_value(&xml, name).map(|v| v.eq_ignore_ascii_case("true"));
        if let Some(v) = xml_value(&xml, "Include") {
            self.include = split(&v, '|');
        }
        if let Some(v) = xml_value(&xml, "ExcludeFolders") {
            self.exclude_folders = split(&v, '|');
        }
        if let Some(v) = xml_value(&xml, "Exclude") {
            self.exclude_types = parse_types(&v);
        }
        if let Some(v) = xml_value(&xml, "Domain") {
            self.domain = v;
        }
        if let Some(v) = xml_value(&xml, "CompressionLevel") {
            self.compression = if v == "0" { Compression::None } else { Compression::Normal };
        }
        self.split = flag("Span").unwrap_or(self.split);
        self.no_restore = flag("NoRestore").unwrap_or(self.no_restore);
        self.overwrite = flag("OverWrite").unwrap_or(self.overwrite);
        Ok(())
    }
}

fn split(text: &str, sep: char) -> Vec<String> {
    text.split(sep).map(|s| s.trim().trim_end_matches('\\').to_string()).filter(|s| !s.is_empty()).collect()
}

fn strip_comments(xml: &str) -> String {
    let mut out = String::new();
    let mut rest = xml;
    while let Some(start) = rest.find("<!--") {
        out.push_str(&rest[..start]);
        rest = rest[start..].find("-->").map_or("", |end| &rest[start + end + 3..]);
    }
    out + rest
}

pub fn xml_value(xml: &str, tag: &str) -> Option<String> {
    let start = xml.find(&format!("<{tag}>"))? + tag.len() + 2;
    let end = xml[start..].find(&format!("</{tag}>"))? + start;
    let text = xml[start..end].trim();
    Some(text.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&apos;", "'").replace("&amp;", "&"))
}

/// `*.mp3*.m4p` ou `mp3, m4p` donnent `.mp3`, `.m4p`.
pub fn parse_types(text: &str) -> Vec<String> {
    text.split(['*', ',', ';', ' '])
        .map(|t| t.trim().trim_start_matches('.').to_lowercase())
        .filter(|t| !t.is_empty())
        .map(|t| format!(".{t}"))
        .collect()
}

/// Sépare un dossier en plus de ses types : `C:\Docs\*.pdf*.xls` ou `C:\Docs*.pdf`.
pub fn parse_include(text: &str) -> (PathBuf, Vec<String>) {
    let (path, types) = text.split_once('*').unwrap_or((text, ""));
    let path = path.trim();
    let trimmed = path.trim_end_matches('\\');
    // « C: » seul désignerait le dossier courant du lecteur, pas sa racine.
    let path = if trimmed.ends_with(':') { format!("{trimmed}\\") } else { trimmed.to_string() };
    (Path::new(&path).to_path_buf(), parse_types(types))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_an_old_config() {
        let xml = r"<A><Parameters><!-- <Include>C:\Non</Include> --><Domain></Domain>
            <Include>C:\Data|C:\Users\Public\Documents\*.pdf*.xls*docx</Include>
            <ExcludeFolders>Pictures|Documents\Sales</ExcludeFolders><Exclude>*.mp3*.m4p</Exclude>
            <OverWrite>True</OverWrite><Span>False</Span></Parameters></A>";
        let mut s = Settings::default();
        s.import(xml).unwrap();
        assert_eq!(s.include.len(), 2);
        assert_eq!(s.exclude_folders, ["Pictures", r"Documents\Sales"]);
        assert_eq!(s.exclude_types, [".mp3", ".m4p"]);
        assert!(s.overwrite && !s.split);
        let (path, types) = parse_include(&s.include[1]);
        assert_eq!(path, Path::new(r"C:\Users\Public\Documents"));
        assert_eq!(types, [".pdf", ".xls", ".docx"]);
        assert_eq!(parse_include(r"D:\").0, Path::new(r"D:\"));
        assert!(s.import("<html/>").is_err());
    }
}
