//! Réglages de l'ordinateur utiles à retrouver ailleurs : Wi-Fi, lecteurs réseau, imprimantes, polices, alimentation.

use crate::format;
use crate::job::{Job, Report};
use crate::settings::xml_value;
use crate::win::{self, Printer, TempFolder};
use serde::{Deserialize, Serialize};
use std::path::Path;
use std::time::Duration;
use winreg::RegKey;
use winreg::enums::{HKEY_CURRENT_USER, HKEY_USERS};

type Res<T> = Result<T, String>;

const FONTS: &str = r"Software\Microsoft\Windows NT\CurrentVersion\Fonts";
/// Aucune de ces commandes ne devrait durer : au-delà, Windows ne répond plus.
const PATIENCE: Option<Duration> = Some(Duration::from_secs(30));

#[derive(Clone, Default, Serialize, Deserialize)]
#[serde(default)]
pub struct Machine {
    pub wifi: Vec<Wifi>,
    pub drives: Vec<NetworkDrive>,
    pub printers: Vec<Printer>,
    /// Nom dans le registre, et nom du fichier rangé dans le profil.
    pub fonts: Vec<(String, String)>,
    pub power: Option<PowerPlan>,
}

#[derive(Clone, Serialize, Deserialize)]
pub struct Wifi {
    pub name: String,
    /// Tel que `netsh` l'écrit et le relit.
    xml: String,
}

#[derive(Clone, PartialEq, Debug, Serialize, Deserialize)]
pub struct NetworkDrive {
    pub letter: String,
    pub path: String,
    pub user: String,
}

#[derive(Clone, Serialize, Deserialize)]
pub struct PowerPlan {
    id: String,
    pub name: String,
    /// Réglages du plan, en hexadécimal ; vide sans les droits administrateur.
    data: String,
}

impl Machine {
    pub fn is_empty(&self) -> bool {
        self.wifi.is_empty() && self.drives.is_empty() && self.printers.is_empty() && self.fonts.is_empty() && self.power.is_none()
    }
}

impl Wifi {
    pub fn has_password(&self) -> bool {
        self.xml.contains("<keyMaterial>")
    }

    /// Sans droits administrateur, Windows rend un mot de passe chiffré, illisible ailleurs : autant l'enlever.
    fn parse(xml: &str) -> Option<Self> {
        let xml = xml.trim_start_matches('\u{feff}');
        let mut xml = xml.to_string();
        if xml_value(&xml, "protected").is_some_and(|p| p.eq_ignore_ascii_case("true"))
            && let (Some(start), Some(end)) = (xml.find("<sharedKey>"), xml.find("</sharedKey>"))
        {
            xml.replace_range(start..end + "</sharedKey>".len(), "");
        }
        Some(Self { name: xml_value(&xml, "name")?, xml })
    }
}

// ---------------------------------------------------------------- lecture

/// `sid` est le compte du profil : ses lecteurs réseau et ses polices ne se lisent que si sa session est ouverte.
pub fn collect(sid: Option<&str>, wifi: bool, devices: bool, job: &Job) -> Machine {
    let mut m = Machine::default();
    if wifi {
        m.wifi = read_wifi().unwrap_or_else(|e| {
            job.info(trf!("Réseaux Wi-Fi non lus : {e}", "Wi-Fi networks not read: {e}"));
            vec![]
        });
    }
    if devices {
        if let Some(user) = sid.and_then(|sid| RegKey::predef(HKEY_USERS).open_subkey(sid).ok()) {
            m.drives = read_drives(&user);
            m.fonts = read_fonts(&user);
        }
        m.printers = win::printers();
        m.power = read_power();
    }
    m
}

fn read_wifi() -> Res<Vec<Wifi>> {
    let folder = TempFolder::new("wifi").map_err(|e| e.to_string())?;
    let mut command = win::windows_program(r"System32\netsh.exe");
    command.args(["wlan", "export", "profile"]).arg(format!("folder={}", folder.0.display()));
    if win::is_admin() {
        command.arg("key=clear");
    }
    // Un ordinateur sans Wi-Fi rend une erreur : il n'y a alors rien à emporter.
    if win::run(&mut command, PATIENCE, &|| false)? != 0 {
        return Ok(vec![]);
    }
    let files = std::fs::read_dir(&folder.0).map_err(|e| e.to_string())?;
    let mut all: Vec<Wifi> = files.flatten().filter_map(|f| Wifi::parse(&std::fs::read_to_string(f.path()).ok()?)).collect();
    all.sort_by_key(|w| w.name.to_lowercase());
    Ok(all)
}

fn read_drives(user: &RegKey) -> Vec<NetworkDrive> {
    let Ok(list) = user.open_subkey("Network") else { return vec![] };
    let read = |letter: String| {
        let key = list.open_subkey(&letter).ok()?;
        let drive = NetworkDrive { letter: letter.to_uppercase(), path: key.get_value("RemotePath").ok()?, user: key.get_value("UserName").unwrap_or_default() };
        Some(drive).filter(NetworkDrive::valid)
    };
    list.enum_keys().flatten().filter_map(read).collect()
}

fn read_fonts(user: &RegKey) -> Vec<(String, String)> {
    let Ok(key) = user.open_subkey(FONTS) else { return vec![] };
    let file = |name: &str| Some(Path::new(&key.get_value::<String, _>(name).ok()?).file_name()?.to_string_lossy().into_owned());
    key.enum_values().flatten().filter_map(|(name, _)| Some((file(&name)?, name))).map(|(file, name)| (name, file)).collect()
}

fn read_power() -> Option<PowerPlan> {
    let list = RegKey::predef(winreg::enums::HKEY_LOCAL_MACHINE).open_subkey(r"SYSTEM\CurrentControlSet\Control\Power\User\PowerSchemes").ok()?;
    let id: String = list.get_value("ActivePowerScheme").ok()?;
    let name: String = list.open_subkey(&id).and_then(|k| k.get_value("FriendlyName")).unwrap_or_default();
    // « @powrprof.dll,-13,High performance » : le nom lisible vient en dernier.
    let name = name.rsplit(',').next().filter(|n| !n.is_empty()).unwrap_or(&id).to_string();
    let data = || -> Option<String> {
        let folder = TempFolder::new("alimentation").ok()?;
        let file = folder.0.join("plan.pow");
        win::run(win::windows_program(r"System32\powercfg.exe").arg("/export").arg(&file).arg(&id), PATIENCE, &|| false).ok()?;
        Some(std::fs::read(&file).ok()?.iter().map(|b| format!("{b:02x}")).collect())
    };
    let data = if win::is_admin() { data().unwrap_or_default() } else { String::new() };
    Some(PowerPlan { id, name, data })
}

// ---------------------------------------------------------------- remise en place

impl NetworkDrive {
    fn valid(&self) -> bool {
        self.letter.len() == 1
            && self.letter.as_bytes()[0].is_ascii_alphabetic()
            && self.path.starts_with(r"\\")
            && self.path.len() > 2
            && !self.path.contains(char::is_control)
            && !self.user.contains(char::is_control)
    }

    /// Inscrit le lecteur comme le fait l'Explorateur : Windows s'y connecte à la prochaine ouverture de session.
    /// Rien n'attend ici un serveur éteint. `false` si la lettre est déjà prise.
    fn connect(&self, user: &RegKey) -> std::io::Result<bool> {
        let key = format!("Network\\{}", self.letter);
        if user.open_subkey(&key).is_ok() || win::letter_used(self.letter.as_bytes()[0]) {
            return Ok(false);
        }
        let (key, _) = user.create_subkey(&key)?;
        key.set_value("RemotePath", &self.path)?;
        key.set_value("UserName", &self.user)?;
        key.set_value("ProviderName", &"Microsoft Windows Network")?;
        for (name, value) in [("ProviderType", 0x2_0000u32), ("ConnectionType", 1), ("ConnectFlags", 0), ("DeferFlags", 4)] {
            key.set_value(name, &value)?;
        }
        Ok(true)
    }
}

impl Wifi {
    fn add(&self) -> Res<()> {
        let folder = TempFolder::new("wifi").map_err(|e| e.to_string())?;
        let file = folder.0.join("reseau.xml");
        std::fs::write(&file, &self.xml).map_err(|e| e.to_string())?;
        let mut command = win::windows_program(r"System32\netsh.exe");
        command.args(["wlan", "add", "profile"]).arg(format!("filename={}", file.display())).arg(if win::is_admin() { "user=all" } else { "user=current" });
        match win::run(&mut command, PATIENCE, &|| false)? {
            0 => Ok(()),
            _ => Err(tr!("Windows l'a refusé, ou cet ordinateur n'a pas de Wi-Fi", "Windows rejected it, or this computer has no Wi-Fi").into()),
        }
    }
}

impl PowerPlan {
    fn activate(&self) -> Res<()> {
        let valid = self.id.len() == 36 && self.id.bytes().all(|b| b == b'-' || b.is_ascii_hexdigit());
        let powercfg = || win::windows_program(r"System32\powercfg.exe");
        let set = || Ok::<bool, String>(win::run(powercfg().args(["/setactive", &self.id]), PATIENCE, &|| false)? == 0);
        if !valid || set()? {
            return if valid { Ok(()) } else { Err(tr!("identifiant invalide", "invalid ID").into()) };
        }
        let bytes: Option<Vec<u8>> = self.data.as_bytes().chunks(2).map(|c| u8::from_str_radix(std::str::from_utf8(c).ok()?, 16).ok()).collect();
        let Some(bytes) = bytes.filter(|b| !b.is_empty()) else {
            return Err(tr!("ce plan n'existe pas ici, et l'archive n'en contient pas les réglages", "this plan doesn't exist here, and the archive doesn't contain its settings").into());
        };
        if !win::is_admin() {
            return Err(tr!("ce plan n'existe pas ici, l'ajouter nécessite les droits administrateur", "this plan doesn't exist here, adding it requires administrator rights").into());
        }
        let folder = TempFolder::new("alimentation").map_err(|e| e.to_string())?;
        let file = folder.0.join("plan.pow");
        std::fs::write(&file, bytes).map_err(|e| e.to_string())?;
        win::run(powercfg().arg("/import").arg(&file).arg(&self.id), PATIENCE, &|| false)?;
        if set()? { Ok(()) } else { Err(tr!("Windows l'a refusé", "Windows rejected it").into()) }
    }
}

/// Déclare une police déjà copiée dans le profil. `false` si son fichier n'y est pas.
fn add_font(user: &RegKey, folder: &Path, name: &str, file: &str) -> std::io::Result<bool> {
    let bare = Path::new(file).file_name().is_some_and(|f| f == file);
    let path = folder.join(file);
    if !bare || !path.is_file() {
        return Ok(false);
    }
    user.create_subkey(FONTS)?.0.set_value(name, &path.as_os_str())?;
    Ok(true)
}

/// Remet en place tout ce que contient `m`, pour le compte ouvert en ce moment. Les imprimantes ne sont que listées.
pub fn apply(m: &Machine, job: &Job) -> Res<Report> {
    let user = RegKey::predef(HKEY_CURRENT_USER);
    let mut facts = vec![];
    job.step(tr!("Réseau et périphériques", "Network and devices"), 0);
    let mut count = |name: &str, done: usize, all: usize| {
        if all > 0 {
            facts.push((name.to_string(), trf!("{} sur {}", "{} of {}", format::number(done as u64), format::number(all as u64))));
        }
    };
    let mut done = 0;
    for w in &m.wifi {
        match w.add() {
            Ok(()) => done += 1,
            Err(e) => job.warn(trf!("Wi-Fi « {} » non ajouté : {e}", "Wi-Fi “{}” not added: {e}", w.name)),
        }
    }
    count(tr!("Réseaux Wi-Fi", "Wi-Fi networks"), done, m.wifi.len());
    done = 0;
    for d in m.drives.iter().filter(|d| d.valid()) {
        match d.connect(&user) {
            Ok(true) => done += 1,
            Ok(false) => job.warn(trf!("Lecteur {}: laissé tel quel, cette lettre est déjà utilisée.", "Drive {}: left as it is, this letter is already in use.", d.letter)),
            Err(e) => job.warn(trf!("Lecteur {}: non ajouté ({e})", "Drive {}: not added ({e})", d.letter)),
        }
    }
    count(tr!("Lecteurs réseau", "Network drives"), done, m.drives.len());
    done = 0;
    let folder = Path::new(&std::env::var_os("LOCALAPPDATA").unwrap_or_default()).join(r"Microsoft\Windows\Fonts");
    for (name, file) in &m.fonts {
        match add_font(&user, &folder, name, file) {
            Ok(true) => done += 1,
            Ok(false) => job.warn(trf!("Police « {name} » absente du profil : restaure d'abord ses fichiers.", "Font “{name}” isn't in the profile: restore its files first.")),
            Err(e) => job.warn(trf!("Police « {name} » non ajoutée ({e})", "Font “{name}” not added ({e})")),
        }
    }
    count(tr!("Polices", "Fonts"), done, m.fonts.len());
    if let Some(p) = &m.power {
        let set = p.activate().inspect_err(|e| job.warn(trf!("Plan d'alimentation « {} » non activé : {e}", "Power plan “{}” not activated: {e}", p.name)));
        count(tr!("Plan d'alimentation", "Power plan"), set.is_ok() as usize, 1);
    }
    if !m.drives.is_empty() || !m.fonts.is_empty() {
        job.info(tr!("Les lecteurs réseau et les polices apparaissent à la prochaine ouverture de session.", "Network drives and fonts appear the next time you sign in."));
    }
    Ok(Report { title: tr!("Réglages remis en place", "Settings restored").into(), facts, path: None, warnings: job.warnings(), restart: false })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn unreadable_wifi_passwords_are_left_out() {
        let xml = |protected| format!("\u{feff}<WLANProfile><name>Chez &amp; moi</name><MSM><security><authEncryption/><sharedKey><protected>{protected}</protected><keyMaterial>abc</keyMaterial></sharedKey></security></MSM></WLANProfile>");
        let clear = Wifi::parse(&xml(false)).unwrap();
        assert!(clear.name == "Chez & moi" && clear.has_password());
        let locked = Wifi::parse(&xml(true)).unwrap();
        assert!(!locked.has_password() && locked.xml.ends_with("<authEncryption/></security></MSM></WLANProfile>"));
        assert!(Wifi::parse("rien").is_none());
    }

    #[test]
    fn drives_and_fonts_round_trip() {
        // Ruche privée dans un fichier temporaire : le registre de l'ordinateur n'est pas touché.
        let dir = TempFolder::new("essai-machine").unwrap();
        std::fs::write(dir.0.join("police.ttf"), b"x").unwrap();
        let free = (b'D'..=b'Z').rev().find(|l| !win::letter_used(*l)).unwrap() as char;
        {
            let root = RegKey::load_app_key(dir.0.join("ruche.dat"), true).unwrap();
            let drive = NetworkDrive { letter: free.to_string(), path: r"\\serveur\données".into(), user: "joe".into() };
            assert!(drive.connect(&root).unwrap());
            assert!(!drive.connect(&root).unwrap(), "une lettre prise n'est jamais remplacée");
            assert_eq!(read_drives(&root), [drive.clone()]);
            for bad in [NetworkDrive { letter: r"X\..".into(), ..drive.clone() }, NetworkDrive { path: r"C:\Windows".into(), ..drive }] {
                assert!(!bad.valid());
            }
            assert!(add_font(&root, &dir.0, "Ma police (TrueType)", "police.ttf").unwrap());
            for refused in ["absente.ttf", r"..\police.ttf", ""] {
                assert!(!add_font(&root, &dir.0, "Piège", refused).unwrap(), "{refused}");
            }
            assert_eq!(read_fonts(&root), [("Ma police (TrueType)".to_string(), "police.ttf".to_string())]);
        }
    }

    #[test]
    fn this_computer_can_be_read() {
        let job = Job::new();
        let m = collect(None, true, true, &job);
        assert!(m.power.is_some_and(|p| p.id.len() == 36 && !p.name.contains('@')), "{}", job.log_text());
        assert_eq!(job.warnings(), 0);
        assert!(!std::env::temp_dir().join(format!("openwizz-{}-wifi", std::process::id())).exists(), "aucun mot de passe ne reste sur le disque");
    }
}
