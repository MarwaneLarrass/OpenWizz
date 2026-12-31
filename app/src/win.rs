//! Tout ce qui parle directement à Windows : comptes, droits, registre des profils, cliché du disque.

use std::ffi::c_void;
use std::os::windows::fs::OpenOptionsExt;
use std::os::windows::io::AsRawHandle;
use std::os::windows::process::CommandExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};
use windows::Win32::Foundation::*;
use windows::Win32::Graphics::Printing::{EnumPrintersW, PRINTER_ENUM_CONNECTIONS, PRINTER_ENUM_LOCAL, PRINTER_INFO_2W};
use windows::Win32::NetworkManagement::NetManagement::*;
use windows::Win32::Security::Authorization::*;
use windows::Win32::Security::*;
use windows::Win32::Storage::FileSystem::*;
use windows::Win32::Storage::Packaging::Appx::{GetPackagePathByFullName, GetPackagesByPackageFamily};
use windows::Win32::System::Console::{ATTACH_PARENT_PROCESS, AttachConsole, GetStdHandle, STD_ERROR_HANDLE, STD_OUTPUT_HANDLE, SetConsoleCtrlHandler, SetStdHandle};
use windows::Win32::System::IO::DeviceIoControl;
use windows::Win32::System::Ioctl::*;
use windows::Win32::System::Registry::{REG_LATEST_FORMAT, RegGetKeySecurity, RegLoadKeyW, RegSaveKeyExW, RegSetKeySecurity, RegUnLoadKeyW};
use windows::Win32::System::Diagnostics::Debug::{SEM_FAILCRITICALERRORS, SetErrorMode};
use windows::Win32::System::LibraryLoader::{LOAD_LIBRARY_SEARCH_SYSTEM32, SetDefaultDllDirectories};
use windows::Win32::System::Power::{ES_CONTINUOUS, ES_SYSTEM_REQUIRED, SetThreadExecutionState};
use windows::Win32::System::SystemInformation::*;
use windows::Win32::System::Threading::*;
use windows::Win32::UI::Shell::{DeleteProfileW, IsUserAnAdmin, ShellExecuteW};
use windows::Win32::UI::WindowsAndMessaging::SW_SHOWNORMAL;
use windows::core::{HSTRING, PCWSTR, PWSTR, w};
use winreg::RegKey;
use winreg::enums::*;

const PROFILE_LIST: &str = r"SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList";
const NO_WINDOW: u32 = 0x0800_0000;
const GENERIC_ALL_RIGHTS: u32 = 0x1000_0000;
const SYSTEM: &str = "S-1-5-18";
const ADMINS: &str = "S-1-5-32-544";
const USERS: &str = "S-1-5-32-545";

type Res<T> = Result<T, String>;

fn hklm() -> RegKey {
    RegKey::predef(HKEY_LOCAL_MACHINE)
}

fn hku() -> RegKey {
    RegKey::predef(HKEY_USERS)
}

fn check(code: WIN32_ERROR, what: &str) -> Res<()> {
    if code == ERROR_SUCCESS {
        Ok(())
    } else {
        Err(trf!("{what} : {}", "{what}: {}", std::io::Error::from_raw_os_error(code.0 as i32)))
    }
}

fn net(code: u32, what: &str) -> Res<()> {
    let text = match code {
        0 => return Ok(()),
        2224 => tr!("ce compte existe déjà", "this account already exists").into(),
        2245 => tr!("le mot de passe ne respecte pas les règles de cet ordinateur", "the password doesn't meet this computer's requirements").into(),
        2452 => tr!("c'est le dernier administrateur de cet ordinateur", "it's the last administrator on this computer").into(),
        2202 => tr!("ce nom d'utilisateur n'est pas valide", "this user name isn't valid").into(),
        2691 => tr!("l'ordinateur est déjà dans un domaine", "the computer is already in a domain").into(),
        1355 => tr!("domaine introuvable", "domain not found").into(),
        1326 => tr!("nom d'utilisateur ou mot de passe refusé", "user name or password rejected").into(),
        c => std::io::Error::from_raw_os_error(c as i32).to_string(),
    };
    Err(trf!("{what} : {text}", "{what}: {text}"))
}

// ---------------------------------------------------------------- fichiers de Windows seulement

/// Les DLL chargées pendant l'exécution viennent de System32 ; `build.rs` règle celles du démarrage.
pub fn only_windows_dlls() {
    let _ = unsafe { SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32) };
}

/// Programme de Windows, par son chemin complet : un nom seul serait d'abord cherché à côté de l'application.
pub fn windows_program(name: &str) -> Command {
    let mut dir = [0u16; 261];
    let n = unsafe { GetSystemWindowsDirectoryW(Some(&mut dir)) } as usize;
    Command::new(Path::new(&String::from_utf16_lossy(&dir[..n])).join(name))
}

/// Lance un programme sans fenêtre et rend son code. Il est arrêté si `stop` le demande ou après `limit`.
pub fn run(command: &mut Command, limit: Option<Duration>, stop: &dyn Fn() -> bool) -> Res<i32> {
    let name = command.get_program().to_string_lossy().rsplit('\\').next().unwrap_or_default().to_string();
    let none = Stdio::null;
    let mut child = command.stdin(none()).stdout(none()).stderr(none()).creation_flags(NO_WINDOW).spawn().map_err(|e| format!("{name} : {e}"))?;
    let started = Instant::now();
    loop {
        if let Some(status) = child.try_wait().map_err(|e| format!("{name} : {e}"))? {
            return Ok(status.code().unwrap_or(-1));
        }
        if stop() || limit.is_some_and(|l| started.elapsed() > l) {
            let _ = child.kill();
            let _ = child.wait();
            return Err(trf!("{name} n'a pas répondu à temps", "{name} didn't respond in time"));
        }
        std::thread::sleep(Duration::from_millis(50));
    }
}

/// Dossier d'installation d'une application de Microsoft, dans `Program Files\WindowsApps`.
pub fn package_folder(family: &str) -> Option<PathBuf> {
    let family = HSTRING::from(family);
    let (mut count, mut length) = (0, 0);
    unsafe {
        let _ = GetPackagesByPackageFamily(&family, &mut count, None, &mut length, None);
        let (mut names, mut buffer) = (vec![PWSTR::null(); count as usize], vec![0u16; length as usize]);
        if count == 0 || GetPackagesByPackageFamily(&family, &mut count, Some(names.as_mut_ptr()), &mut length, Some(PWSTR(buffer.as_mut_ptr()))) != ERROR_SUCCESS {
            return None;
        }
        let (mut path, mut size) = (vec![0u16; 1 << 15], 1 << 15);
        let found = GetPackagePathByFullName(PCWSTR(names.first()?.0), &mut size, Some(PWSTR(path.as_mut_ptr())));
        (found == ERROR_SUCCESS).then(|| text_of(&path).into())
    }
}

/// Dossier provisoire, effacé à la fin avec tout son contenu.
pub struct TempFolder(pub PathBuf);

impl TempFolder {
    pub fn new(name: &str) -> std::io::Result<Self> {
        let path = std::env::temp_dir().join(format!("openwizz-{}-{name}", std::process::id()));
        let _ = std::fs::remove_dir_all(&path);
        std::fs::create_dir(&path).map(|_| Self(path))
    }
}

impl Drop for TempFolder {
    fn drop(&mut self) {
        let _ = std::fs::remove_dir_all(&self.0);
    }
}

// ---------------------------------------------------------------- identité

/// Identifiant de sécurité Windows, sous sa forme binaire.
pub struct Sid(Vec<u8>);

impl Sid {
    pub fn parse(text: &str) -> Res<Self> {
        let mut sid = PSID::default();
        unsafe {
            ConvertStringSidToSidW(&HSTRING::from(text), &mut sid).map_err(|e| trf!("SID {text} : {}", "SID {text}: {}", e.message()))?;
            let bytes = std::slice::from_raw_parts(sid.0 as *const u8, GetLengthSid(sid) as usize).to_vec();
            LocalFree(Some(HLOCAL(sid.0)));
            Ok(Self(bytes))
        }
    }

    fn psid(&self) -> PSID {
        PSID(self.0.as_ptr() as *mut c_void)
    }
}

impl std::fmt::Display for Sid {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
        let mut text = PWSTR::null();
        unsafe {
            if ConvertSidToStringSidW(self.psid(), &mut text).is_ok() {
                f.write_str(&text.to_string().unwrap_or_default())?;
                LocalFree(Some(HLOCAL(text.0 as *mut c_void)));
            }
        }
        Ok(())
    }
}

/// Domaine et nom du compte qui porte ce SID.
pub fn account_of(sid: &str) -> Option<(String, String)> {
    let sid = Sid::parse(sid).ok()?;
    let (mut name, mut domain) = ([0u16; 257], [0u16; 257]);
    let (mut n, mut d) = (257, 257);
    let mut kind = SID_NAME_USE::default();
    unsafe {
        LookupAccountSidW(
            PCWSTR::null(),
            sid.psid(),
            Some(PWSTR(name.as_mut_ptr())),
            &mut n,
            Some(PWSTR(domain.as_mut_ptr())),
            &mut d,
            &mut kind,
        )
        .ok()?;
    }
    Some((String::from_utf16_lossy(&domain[..d as usize]), String::from_utf16_lossy(&name[..n as usize])))
}

/// SID d'un compte utilisateur ; `None` s'il n'existe pas ou si c'est un groupe.
pub fn sid_of(domain: &str, user: &str) -> Option<String> {
    let account = HSTRING::from(format!("{domain}\\{user}"));
    let mut sid = [0u8; 68];
    let mut dom = [0u16; 257];
    let (mut s, mut d) = (68, 257);
    let mut kind = SID_NAME_USE::default();
    unsafe {
        LookupAccountNameW(
            PCWSTR::null(),
            &account,
            Some(PSID(sid.as_mut_ptr() as *mut c_void)),
            &mut s,
            Some(PWSTR(dom.as_mut_ptr())),
            &mut d,
            &mut kind,
        )
        .ok()?;
    }
    (kind == SidTypeUser).then(|| Sid(sid[..s as usize].to_vec()).to_string())
}

pub fn computer_name() -> String {
    std::env::var("COMPUTERNAME").unwrap_or_default()
}

pub fn is_local(domain: &str) -> bool {
    domain.is_empty() || domain == "." || domain.eq_ignore_ascii_case(&computer_name())
}

pub fn windows_version() -> String {
    let Ok(key) = hklm().open_subkey(r"SOFTWARE\Microsoft\Windows NT\CurrentVersion") else { return "Windows".into() };
    let get = |n: &str| key.get_value::<String, _>(n).unwrap_or_default();
    let build: u32 = get("CurrentBuild").parse().unwrap_or(0);
    // Windows 11 s'annonce encore « Windows 10 » dans cette valeur.
    let name = get("ProductName");
    let name = if build >= 22000 { name.replace("Windows 10", "Windows 11") } else { name };
    format!("{name} {} ({build})", get("DisplayVersion"))
}

// ---------------------------------------------------------------- terminal

/// Écrit dans le terminal qui a lancé l'application. Lancée d'un double clic, elle n'en a pas.
pub fn attach_console() {
    unsafe {
        // Se rattacher remplace aussi une sortie envoyée dans un fichier (`> liste.txt`) : elle est remise après.
        let redirected = [STD_OUTPUT_HANDLE, STD_ERROR_HANDLE].map(|id| (id, GetStdHandle(id).ok().filter(|h| [FILE_TYPE_DISK, FILE_TYPE_PIPE].contains(&GetFileType(*h)))));
        let _ = AttachConsole(ATTACH_PARENT_PROCESS);
        for (id, handle) in redirected {
            let _ = handle.map(|h| SetStdHandle(id, h));
        }
    }
}

static INTERRUPT: std::sync::OnceLock<fn() -> bool> = std::sync::OnceLock::new();

/// Appelle `action` à chaque Ctrl+C. Elle rend vrai si elle s'en est chargée ; sinon, le programme s'arrête.
pub fn on_interrupt(action: fn() -> bool) {
    unsafe extern "system" fn handler(_: u32) -> windows::core::BOOL {
        INTERRUPT.get().is_some_and(|f| f()).into()
    }
    let _ = INTERRUPT.set(action);
    let _ = unsafe { SetConsoleCtrlHandler(Some(handler), true) };
}

// ---------------------------------------------------------------- droits de l'application

pub fn is_admin() -> bool {
    unsafe { IsUserAnAdmin().as_bool() }
}

/// Relance l'application avec les droits administrateur ; `false` si la personne refuse.
pub fn relaunch_as_admin(args: &[String]) -> bool {
    let Ok(exe) = std::env::current_exe() else { return false };
    let args: Vec<String> = args.iter().map(|a| format!("\"{}\"", a.trim_end_matches('\\'))).collect();
    let result = unsafe {
        ShellExecuteW(
            None,
            w!("runas"),
            &HSTRING::from(exe.as_os_str()),
            &HSTRING::from(args.join(" ")),
            PCWSTR::null(),
            SW_SHOWNORMAL,
        )
    };
    result.0 as usize > 32
}

/// Active les droits de sauvegarde et de restauration, pour lire et écrire les profils des autres comptes.
pub fn enable_privileges() {
    unsafe {
        let mut token = HANDLE::default();
        if OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &mut token).is_err() {
            return;
        }
        for name in [w!("SeBackupPrivilege"), w!("SeRestorePrivilege"), w!("SeTakeOwnershipPrivilege"), w!("SeSecurityPrivilege")] {
            let mut luid = LUID::default();
            if LookupPrivilegeValueW(PCWSTR::null(), name, &mut luid).is_ok() {
                let state = TOKEN_PRIVILEGES {
                    PrivilegeCount: 1,
                    Privileges: [LUID_AND_ATTRIBUTES { Luid: luid, Attributes: SE_PRIVILEGE_ENABLED }],
                };
                let _ = AdjustTokenPrivileges(token, false, Some(&state), 0, None, None);
            }
        }
        let _ = CloseHandle(token);
    }
}

// ---------------------------------------------------------------- profils connus de Windows

pub struct KnownProfile {
    pub sid: String,
    pub path: PathBuf,
    pub loaded: bool,
}

fn expand(text: &str) -> String {
    let mut out = text.to_string();
    for name in ["SystemDrive", "SystemRoot", "ProgramData", "PUBLIC"] {
        let tag = format!("%{name}%");
        if let (Some(at), Ok(value)) = (out.to_lowercase().find(&tag.to_lowercase()), std::env::var(name)) {
            out.replace_range(at..at + tag.len(), &value);
        }
    }
    out
}

pub fn profiles_directory() -> PathBuf {
    let dir = hklm().open_subkey(PROFILE_LIST).and_then(|k| k.get_value::<String, _>("ProfilesDirectory"));
    PathBuf::from(expand(&dir.unwrap_or_else(|_| r"%SystemDrive%\Users".into())))
}

/// Comptes humains seulement : locaux et de domaine (`S-1-5-21`), et Microsoft Entra (`S-1-12-1`).
pub fn known_profiles() -> Vec<KnownProfile> {
    let Ok(list) = hklm().open_subkey(PROFILE_LIST) else { return vec![] };
    list.enum_keys()
        .flatten()
        .filter(|sid| (sid.starts_with("S-1-5-21-") || sid.starts_with("S-1-12-1-")) && !sid.ends_with(".bak"))
        .filter_map(|sid| {
            let path: String = list.open_subkey(&sid).ok()?.get_value("ProfileImagePath").ok()?;
            Some(KnownProfile { path: PathBuf::from(expand(&path)), loaded: is_loaded(&sid), sid })
        })
        .collect()
}

pub fn profile_path(sid: &str) -> Option<PathBuf> {
    known_profiles().into_iter().find(|p| p.sid == sid).map(|p| p.path)
}

/// Vrai si le registre de ce compte est chargé, donc si sa session est ouverte.
pub fn is_loaded(sid: &str) -> bool {
    hku().open_subkey_with_flags(sid, KEY_READ).is_ok_and(|k| k.enum_keys().next().is_some())
        || hku().open_subkey(sid).is_err_and(|e| e.raw_os_error() == Some(5))
}

/// Efface le dossier d'un profil et son inscription dans Windows.
/// À n'appeler que par `tasks::delete_profile`, qui écarte les sessions ouvertes.
pub fn delete_profile(sid: &str) -> Res<()> {
    unsafe { DeleteProfileW(&HSTRING::from(sid), PCWSTR::null(), PCWSTR::null()) }.map_err(|e| {
        trf!("Windows n'a pas pu tout effacer : {} Une partie du dossier a peut-être déjà disparu.", "Windows couldn't delete everything: {} Part of the folder may already be gone.", e.message())
    })
}

/// Supprime un compte de cet ordinateur. `false` s'il reste : compte d'un domaine, ou intégré à Windows.
/// À n'appeler que par `tasks::delete_profile`, qui écarte les sessions ouvertes.
pub fn delete_account(domain: &str, user: &str, sid: &str) -> Res<bool> {
    // Windows supprime par le nom : il doit bien désigner ce compte, et pas un autre du même nom.
    if !is_local(domain) || sid_of(domain, user).as_deref() != Some(sid) {
        return Ok(false);
    }
    match unsafe { NetUserDel(PCWSTR::null(), &HSTRING::from(user)) } {
        1371 => Ok(false),
        code => net(code, tr!("Suppression du compte", "Deleting the account")).map(|_| true),
    }
}

/// Fond d'écran réglé pour ce compte, si sa session est ouverte.
pub fn wallpaper(sid: &str) -> Option<PathBuf> {
    let path: String = hku().open_subkey(format!(r"{sid}\Control Panel\Desktop")).ok()?.get_value("WallPaper").ok()?;
    Some(PathBuf::from(path)).filter(|p| p.is_file())
}

/// Inscrit le dossier comme profil du compte, avec les mêmes valeurs que l'application d'origine.
pub fn register_profile(sid: &str, path: &Path) -> Res<()> {
    let run = || -> std::io::Result<()> {
        let (key, _) = hklm().create_subkey(format!(r"{PROFILE_LIST}\{sid}"))?;
        let text = path.as_os_str();
        let mut value = winreg::types::ToRegValue::to_reg_value(&text);
        value.vtype = REG_EXPAND_SZ;
        key.set_raw_value("ProfileImagePath", &value)?;
        key.set_value("CentralProfile", &"")?;
        for name in ["Flags", "State", "RefCount", "ProfileLoadTimeLow", "ProfileLoadTimeHigh"] {
            key.set_value(name, &0u32)?;
        }
        let bytes = Sid::parse(sid).map_err(std::io::Error::other)?.0;
        key.set_raw_value("Sid", &winreg::RegValue { bytes: bytes.into(), vtype: REG_BINARY })
    };
    run().map_err(|e| trf!("Inscription du profil auprès de Windows : {e}", "Registering the profile with Windows: {e}"))
}

pub fn set_default_logon(domain: &str, user: &str, sid: &str) -> Res<()> {
    let run = || -> std::io::Result<()> {
        let shown = if is_local(domain) { computer_name() } else { domain.to_string() };
        let account = if is_local(domain) { format!(".\\{user}") } else { format!("{domain}\\{user}") };
        let key = hklm().open_subkey_with_flags(r"SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon", KEY_WRITE)?;
        key.set_value("DefaultUserName", &user)?;
        key.set_value("DefaultDomainName", &shown)?;
        key.set_value("AutoAdminLogon", &"0")?;
        let ui = r"SOFTWARE\Microsoft\Windows\CurrentVersion\Authentication\LogonUI";
        let key = hklm().open_subkey_with_flags(ui, KEY_WRITE)?;
        key.set_value("LastLoggedOnUser", &account)?;
        key.set_value("LastLoggedOnSAMUser", &account)?;
        key.set_value("LastLoggedOnDisplayName", &user)?;
        key.set_value("LastLoggedOnUserSID", &sid)?;
        key.set_value("SelectedUserSID", &sid)
    };
    run().map_err(|e| trf!("Compte proposé à l'ouverture de session : {e}", "Account suggested at sign-in: {e}"))
}

// ---------------------------------------------------------------- droits sur les fichiers

/// Crée le dossier avec le contrôle total pour Système, Administrateurs et l'utilisateur, et rien pour les autres.
/// À faire avant d'y copier : `C:\Users` laisse tout le monde lire les dossiers qu'on y crée.
pub fn create_private_folder(path: &Path, sid: &str) -> Res<()> {
    std::fs::create_dir(path).map_err(|e| trf!("Création du dossier : {e}", "Creating the folder: {e}"))?;
    protect(path, sid).inspect_err(|_| _ = std::fs::remove_dir(path))
}

fn protect(path: &Path, sid: &str) -> Res<()> {
    let sids = [Sid::parse(SYSTEM)?, Sid::parse(sid)?, Sid::parse(ADMINS)?];
    let name = HSTRING::from(path.as_os_str());
    let entries = sids.each_ref().map(full_access);
    unsafe {
        let mut acl = std::ptr::null_mut();
        check(SetEntriesInAclW(Some(&entries), None, &mut acl), tr!("Droits du dossier", "Folder permissions"))?;
        let set = SetNamedSecurityInfoW(
            &name,
            SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
            None,
            None,
            Some(acl),
            None,
        );
        LocalFree(Some(HLOCAL(acl as *mut c_void)));
        check(set, tr!("Droits du dossier", "Folder permissions"))
    }
}

/// Rend l'utilisateur propriétaire du dossier et de tout son contenu.
pub fn give_folder(path: &Path, sid: &str) -> Res<()> {
    let sid = Sid::parse(sid)?;
    unsafe {
        check(
            TreeSetNamedSecurityInfoW(
                &HSTRING::from(path.as_os_str()),
                SE_FILE_OBJECT,
                OWNER_SECURITY_INFORMATION,
                Some(sid.psid()),
                None,
                None,
                None,
                TREE_SEC_INFO_SET,
                None,
                ProgressInvokeNever,
                None,
            ),
            tr!("Propriétaire du dossier", "Folder owner"),
        )
    }
}

fn full_access(sid: &Sid) -> EXPLICIT_ACCESS_W {
    EXPLICIT_ACCESS_W {
        grfAccessPermissions: GENERIC_ALL_RIGHTS,
        grfAccessMode: GRANT_ACCESS,
        grfInheritance: SUB_CONTAINERS_AND_OBJECTS_INHERIT,
        Trustee: TRUSTEE_W { TrusteeForm: TRUSTEE_IS_SID, ptstrName: PWSTR(sid.0.as_ptr() as *mut u16), ..Default::default() },
    }
}

/// Emplacement réel d'un fichier ouvert, une fois tous les liens suivis.
pub fn real_path_of(file: &std::fs::File) -> Option<PathBuf> {
    let mut path = vec![0u16; 1 << 15];
    let n = unsafe { GetFinalPathNameByHandleW(HANDLE(file.as_raw_handle()), &mut path, FILE_NAME_NORMALIZED) } as usize;
    (1..path.len()).contains(&n).then(|| String::from_utf16_lossy(&path[..n]).into())
}

pub fn set_attributes(path: &Path, attributes: u32) {
    let _ = unsafe { SetFileAttributesW(&HSTRING::from(path.as_os_str()), FILE_FLAGS_AND_ATTRIBUTES(attributes)) };
}

pub fn free_space(path: &Path) -> Option<u64> {
    // Le dossier peut ne pas exister encore : on remonte jusqu'à un parent réel.
    let dir = path.ancestors().find(|p| p.is_dir())?;
    let mut free = 0;
    unsafe { GetDiskFreeSpaceExW(&HSTRING::from(dir.as_os_str()), Some(&mut free), None, None).ok()? };
    Some(free)
}

/// Disque local ou amovible, avec sa place libre.
pub struct Drive {
    pub root: String,
    pub label: String,
    pub total: u64,
    pub free: u64,
    pub fat32: bool,
}

fn text_of(buffer: &[u16]) -> String {
    String::from_utf16_lossy(buffer.split(|c| *c == 0).next().unwrap_or_default())
}

/// Un lecteur de cartes vide rend une erreur au lieu d'ouvrir un message de Windows.
pub fn silence_empty_drives() {
    unsafe { SetErrorMode(SEM_FAILCRITICALERRORS) };
}

/// Nom et système de fichiers du disque qui contient ce chemin.
fn volume_of(path: &Path) -> Option<(String, String)> {
    let mut root = [0u16; 261];
    let (mut label, mut system) = ([0u16; 261], [0u16; 261]);
    unsafe {
        GetVolumePathNameW(&HSTRING::from(path.as_os_str()), &mut root).ok()?;
        GetVolumeInformationW(PCWSTR(root.as_ptr()), Some(&mut label), None, None, None, Some(&mut system)).ok()?;
    }
    Some((text_of(&label), text_of(&system)))
}

/// Vrai si ce disque refuse les fichiers de plus de 4 Go.
pub fn is_fat32(path: &Path) -> bool {
    volume_of(path).is_some_and(|v| v.1.starts_with("FAT"))
}

/// Vrai pour un disque dur, dont le bras se déplace : y lire plusieurs fichiers à la fois ralentit tout.
/// Un disque local qui ne répond pas (certains boîtiers USB) est traité comme un disque dur ; un partage réseau, non.
pub fn spins(path: &Path) -> bool {
    let (mut root, mut volume) = ([0u16; 261], [0u16; 261]);
    let found = unsafe {
        GetVolumePathNameW(&HSTRING::from(path.as_os_str()), &mut root).is_ok()
            && GetVolumeNameForVolumeMountPointW(PCWSTR(root.as_ptr()), &mut volume).is_ok()
    };
    if !found {
        return false;
    }
    // Aucun droit demandé sur le volume : la question marche sans être administrateur.
    let device = std::fs::File::options().access_mode(0).open(text_of(&volume).trim_end_matches('\\'));
    let Ok(device) = device else { return true };
    let query = STORAGE_PROPERTY_QUERY { PropertyId: StorageDeviceSeekPenaltyProperty, QueryType: PropertyStandardQuery, ..Default::default() };
    let mut answer = DEVICE_SEEK_PENALTY_DESCRIPTOR::default();
    let asked = unsafe {
        DeviceIoControl(
            HANDLE(device.as_raw_handle()),
            IOCTL_STORAGE_QUERY_PROPERTY,
            Some((&raw const query).cast()),
            size_of_val(&query) as u32,
            Some((&raw mut answer).cast()),
            size_of_val(&answer) as u32,
            None,
            None,
        )
    };
    asked.is_err() || answer.IncursSeekPenalty != 0
}

pub fn letter_used(letter: u8) -> bool {
    let used = unsafe { GetLogicalDrives() };
    used >> (letter.to_ascii_uppercase() - b'A') & 1 == 1
}

#[derive(Clone, serde::Serialize, serde::Deserialize)]
pub struct Printer {
    pub name: String,
    pub driver: String,
    pub port: String,
    /// Adresse sur le réseau, quand Windows la connaît.
    pub address: String,
}

/// Imprimantes de cet ordinateur et du compte ouvert, sans les imprimantes virtuelles (PDF, fax…).
pub fn printers() -> Vec<Printer> {
    let flags = PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS;
    let (mut size, mut count) = (0, 0);
    unsafe {
        let _ = EnumPrintersW(flags, PCWSTR::null(), 2, None, &mut size, &mut count);
        // Mots de 8 octets : la liste commence par des structures, qui doivent être alignées.
        let mut buffer = vec![0u64; (size as usize).div_ceil(8)];
        let bytes = std::slice::from_raw_parts_mut(buffer.as_mut_ptr().cast::<u8>(), buffer.len() * 8);
        // Aucune imprimante, ou service d'impression arrêté.
        if size == 0 || EnumPrintersW(flags, PCWSTR::null(), 2, Some(bytes), &mut size, &mut count).is_err() {
            return vec![];
        }
        let ports = hklm().open_subkey(r"SYSTEM\CurrentControlSet\Control\Print\Monitors\Standard TCP/IP Port\Ports");
        let text = |t: PWSTR| if t.is_null() { String::new() } else { t.to_string().unwrap_or_default() };
        std::slice::from_raw_parts(buffer.as_ptr().cast::<PRINTER_INFO_2W>(), count as usize)
            .iter()
            .map(|p| {
                let port = text(p.pPortName);
                let key = ports.as_ref().ok().and_then(|k| k.open_subkey(&port).ok());
                let read = |name| key.as_ref().and_then(|k| k.get_value::<String, _>(name).ok()).filter(|v| !v.is_empty());
                Printer { name: text(p.pPrinterName), driver: text(p.pDriverName), address: read("HostName").or_else(|| read("IPAddress")).unwrap_or_default(), port }
            })
            .filter(|p| !["PORTPROMPT:", "NUL:", "SHRFAX:", "FILE:"].contains(&p.port.to_uppercase().as_str()))
            .collect()
    }
}

/// Les disques réseau sont laissés de côté : un partage absent ferait attendre longtemps.
pub fn drives() -> Vec<Drive> {
    const REMOVABLE: u32 = 2;
    const FIXED: u32 = 3;
    let read = |letter: char| {
        let root = format!("{letter}:\\");
        if ![REMOVABLE, FIXED].contains(&unsafe { GetDriveTypeW(&HSTRING::from(&root)) }) {
            return None;
        }
        let (label, system) = volume_of(Path::new(&root))?;
        let (mut free, mut total) = (0, 0);
        unsafe { GetDiskFreeSpaceExW(&HSTRING::from(&root), Some(&mut free), Some(&mut total), None).ok()? };
        Some(Drive { root, label, total, free, fat32: system.starts_with("FAT") })
    };
    ('A'..='Z').filter_map(read).collect()
}

pub fn free_memory() -> u64 {
    let mut status = MEMORYSTATUSEX { dwLength: size_of::<MEMORYSTATUSEX>() as u32, ..Default::default() };
    unsafe { GlobalMemoryStatusEx(&mut status) }.map_or(1 << 30, |_| status.ullAvailPhys)
}

/// Empêche la mise en veille tant que le fil appelant travaille.
pub fn keep_awake() {
    unsafe { SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED) };
}

/// Vrai pour un fichier ou un dossier géré par OneDrive, dont le contenu se lit normalement.
/// Les autres points d'analyse sont des jonctions, des liens ou des alias d'applications.
pub fn is_cloud(path: &Path) -> bool {
    let mut data = WIN32_FIND_DATAW::default();
    let tag = unsafe {
        let Ok(handle) = FindFirstFileW(&HSTRING::from(path.as_os_str()), &mut data) else { return false };
        let _ = FindClose(handle);
        data.dwReserved0
    };
    tag & 0xFFFF_0FFF == 0x9000_001A || tag == 0x8000_0021
}

fn is_outside(folder: &str, profile: &Path) -> bool {
    !folder.to_uppercase().starts_with("%USERPROFILE%") && strip_path_prefix(folder, &profile.to_string_lossy()).is_none()
}

/// Dossiers connus (Documents, Images…) que la personne a déplacés hors de son profil.
pub fn folders_outside(sid: &str, profile: &Path) -> Vec<PathBuf> {
    let key = format!(r"{sid}\Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders");
    let Ok(key) = hku().open_subkey(key) else { return vec![] };
    let downloads = "{374DE290-123F-4565-9164-39C4925E467B}";
    ["Desktop", "Personal", "My Pictures", "My Music", "My Video", downloads]
        .iter()
        .filter_map(|name| key.get_value::<String, _>(name).ok())
        .filter(|text| is_outside(text, profile))
        .map(|text| PathBuf::from(expand(&text)))
        .filter(|path| path.is_dir())
        .collect()
}

// ---------------------------------------------------------------- registre d'un profil hors ligne

/// Ruche de registre montée sous HKEY_USERS, démontée à la fin.
struct Hive(HSTRING);

impl Hive {
    fn load(file: &Path) -> Res<Self> {
        let name = HSTRING::from(format!("OpenWizz-{}", std::process::id()));
        let code = unsafe { RegLoadKeyW(windows::Win32::System::Registry::HKEY_USERS, &name, &HSTRING::from(file.as_os_str())) };
        check(code, &trf!("Chargement de {}", "Loading {}", file.display()))?;
        Ok(Self(name))
    }

    fn open(&self) -> Res<RegKey> {
        hku().open_subkey_with_flags(self.0.to_string_lossy(), KEY_ALL_ACCESS).map_err(|e| trf!("Registre du profil : {e}", "Profile registry: {e}"))
    }
}

impl Drop for Hive {
    fn drop(&mut self) {
        let _ = unsafe { RegUnLoadKeyW(windows::Win32::System::Registry::HKEY_USERS, &self.0) };
    }
}

pub struct HiveChange<'a> {
    pub old_sid: Option<&'a str>,
    pub new_sid: &'a str,
    pub old_path: &'a str,
    pub new_path: &'a Path,
    pub wallpaper: Option<&'a Path>,
}

/// Adapte `NTUSER.DAT` et `UsrClass.dat` au nouveau compte. Rend les clés qui gardent l'ancien.
pub fn adapt_registry(change: &HiveChange) -> Res<Vec<String>> {
    let mut left;
    {
        let hive = Hive::load(&change.new_path.join("NTUSER.DAT"))?;
        let root = hive.open()?;
        left = give_to(&root, change)?;
        let _ = root.delete_subkey_all(r"Software\Microsoft\Internet Explorer\IntelliForms\Storage2");
        move_shell_folders(&root, change.old_path, change.new_path);
        if let Some(image) = change.wallpaper
            && let Ok(desktop) = root.open_subkey_with_flags(r"Control Panel\Desktop", KEY_WRITE)
        {
            let _ = desktop.set_value("WallPaper", &image.as_os_str());
        }
    }
    let classes = change.new_path.join(r"AppData\Local\Microsoft\Windows\UsrClass.dat");
    if classes.is_file() {
        let hive = Hive::load(&classes)?;
        let root = hive.open()?;
        left.extend(give_to(&root, change)?);
        let _ = root.delete_subkey_all(r"Local Settings\Software\Microsoft\Windows\CurrentVersion\AppModel\Repository");
    }
    Ok(left)
}

fn move_shell_folders(root: &RegKey, old: &str, new: &Path) {
    // Windows lit surtout « User Shell Folders », où OneDrive écrit des chemins complets.
    // Les polices installées pour un seul compte sont notées de la même façon.
    let explorer = r"Software\Microsoft\Windows\CurrentVersion\Explorer";
    for folders in [format!(r"{explorer}\Shell Folders"), format!(r"{explorer}\User Shell Folders"), r"Software\Microsoft\Windows NT\CurrentVersion\Fonts".into()] {
        let Ok(key) = root.open_subkey_with_flags(folders, KEY_READ | KEY_WRITE) else { continue };
        let names: Vec<_> = key.enum_values().flatten().map(|(name, value)| (name, value.vtype)).collect();
        for (name, kind) in names {
            if let Ok(value) = key.get_value::<String, _>(&name)
                && let Some(rest) = strip_path_prefix(&value, old)
            {
                let moved = format!("{}{rest}", new.display());
                let mut value = winreg::types::ToRegValue::to_reg_value(&moved);
                value.vtype = kind;
                let _ = key.set_raw_value(&name, &value);
            }
        }
    }
}

/// Reste de `path` après le dossier `base`, sans tenir compte des majuscules.
fn strip_path_prefix<'a>(path: &'a str, base: &str) -> Option<&'a str> {
    let base = base.trim_end_matches('\\');
    let head = path.get(..base.len())?;
    let rest = &path[base.len()..];
    (!base.is_empty() && head.to_lowercase() == base.to_lowercase() && (rest.is_empty() || rest.starts_with('\\'))).then_some(rest)
}

fn raw(key: &RegKey) -> windows::Win32::System::Registry::HKEY {
    windows::Win32::System::Registry::HKEY(key.raw_handle() as *mut c_void)
}

fn give_to(root: &RegKey, change: &HiveChange) -> Res<Vec<String>> {
    let new = Sid::parse(change.new_sid)?;
    // L'accès total à la racine d'abord : il se propage aux clés qui héritent.
    let sids = [Sid::parse(SYSTEM)?, Sid::parse(change.new_sid)?, Sid::parse(ADMINS)?];
    let entries = sids.each_ref().map(full_access);
    unsafe {
        let mut old_acl = std::ptr::null_mut();
        let mut acl = std::ptr::null_mut();
        let mut descriptor = PSECURITY_DESCRIPTOR::default();
        let handle = HANDLE(raw(root).0);
        let info = DACL_SECURITY_INFORMATION;
        check(GetSecurityInfo(handle, SE_REGISTRY_KEY, info, None, None, Some(&mut old_acl), None, Some(&mut descriptor)), tr!("Droits du registre", "Registry permissions"))?;
        let made = SetEntriesInAclW(Some(&entries), Some(old_acl), &mut acl);
        LocalFree(Some(HLOCAL(descriptor.0)));
        check(made, tr!("Droits du registre", "Registry permissions"))?;
        let set = SetSecurityInfo(handle, SE_REGISTRY_KEY, info, None, None, Some(acl), None);
        LocalFree(Some(HLOCAL(acl as *mut c_void)));
        check(set, tr!("Droits du registre", "Registry permissions"))?;
    }
    let old = change.old_sid.filter(|s| *s != change.new_sid).and_then(|s| Sid::parse(s).ok());
    // Deux SID d'utilisateur ont la même longueur, donc le remplacement se fait sur place.
    let mut left = vec![];
    if let Some(old) = old.filter(|o| o.0.len() == new.0.len()) {
        replace_sid(root, "", &old.0, &new.0, &mut left);
    }
    Ok(left)
}

/// Remplace un SID par un autre dans les droits de la clé et de toutes ses sous-clés. Celles où il reste vont dans `left`.
fn replace_sid(key: &RegKey, path: &str, old: &[u8], new: &[u8], left: &mut Vec<String>) {
    let info = OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION;
    unsafe {
        let mut size = 0;
        let _ = RegGetKeySecurity(raw(key), info, None, &mut size);
        let mut buffer = vec![0u8; size as usize];
        let descriptor = PSECURITY_DESCRIPTOR(buffer.as_mut_ptr() as *mut c_void);
        let read = RegGetKeySecurity(raw(key), info, Some(descriptor), &mut size) == ERROR_SUCCESS;
        if !read || (patch(&mut buffer, old, new) && RegSetKeySecurity(raw(key), info, descriptor) != ERROR_SUCCESS) {
            left.push(path.into());
        }
    }
    for name in key.enum_keys().flatten() {
        let path = if path.is_empty() { name.clone() } else { format!("{path}\\{name}") };
        // Un lien de registre mènerait hors du profil : on l'ouvre lui-même, sans le suivre.
        let open = |options, access| key.open_subkey_with_options_flags(&name, REG_OPTION_OPEN_LINK | options, access);
        // Windows se réserve certaines clés, même face à un administrateur : son droit de restauration les ouvre.
        // Sinon, les lire suffit pour savoir s'il y avait quelque chose à remplacer.
        let child = open(0, KEY_READ | WRITE_DAC_OWNER).or_else(|_| open(REG_OPTION_BACKUP_RESTORE, KEY_READ | WRITE_DAC_OWNER)).or_else(|_| open(0, KEY_READ));
        match child {
            Ok(child) => replace_sid(&child, &path, old, new, left),
            Err(_) => left.push(path),
        }
    }
}

const WRITE_DAC_OWNER: u32 = 0x000C_0000;

fn patch(buffer: &mut [u8], old: &[u8], new: &[u8]) -> bool {
    let mut changed = false;
    let mut at = 0;
    while at + old.len() <= buffer.len() {
        if &buffer[at..at + old.len()] == old {
            buffer[at..at + old.len()].copy_from_slice(new);
            changed = true;
            at += old.len();
        } else {
            at += 4; // les SID sont alignés sur 4 octets
        }
    }
    changed
}

// ---------------------------------------------------------------- ordinateur et comptes

#[derive(Clone, Default)]
pub struct NewAccount {
    pub full_name: String,
    pub description: String,
    pub password: String,
    pub admin: bool,
    pub must_change: bool,
    pub cannot_change: bool,
    pub never_expires: bool,
    pub disabled: bool,
}

pub fn create_account(user: &str, new: &NewAccount) -> Res<()> {
    let wide = |s: &str| s.encode_utf16().chain([0]).collect::<Vec<u16>>();
    let mut text = [user, &new.password, &new.full_name, &new.description].map(wide);
    let [name, password, full_name, comment] = text.each_mut().map(|t| PWSTR(t.as_mut_ptr()));
    let mut flags = UF_SCRIPT | USER_ACCOUNT_FLAGS(UF_NORMAL_ACCOUNT);
    for (on, flag) in [
        (new.cannot_change, UF_PASSWD_CANT_CHANGE),
        (new.never_expires, UF_DONT_EXPIRE_PASSWD),
        (new.disabled, UF_ACCOUNTDISABLE),
    ] {
        if on {
            flags |= flag;
        }
    }
    let info = USER_INFO_3 {
        usri3_name: name,
        usri3_password: password,
        usri3_priv: USER_PRIV_USER,
        usri3_comment: comment,
        usri3_full_name: full_name,
        usri3_flags: flags,
        usri3_acct_expires: u32::MAX,
        usri3_max_storage: u32::MAX,
        usri3_primary_group_id: 0x201,
        usri3_password_expired: new.must_change as u32,
        ..Default::default()
    };
    unsafe {
        net(NetUserAdd(PCWSTR::null(), 3, &info as *const _ as *const u8, None), tr!("Création du compte", "Creating the account"))?;
        let sid = sid_of(&computer_name(), user).ok_or(tr!("Le compte créé est introuvable.", "The new account can't be found."))?;
        let sid = Sid::parse(&sid)?;
        let member = LOCALGROUP_MEMBERS_INFO_0 { lgrmi0_sid: sid.psid() };
        // Le nom du groupe change avec la langue de Windows : on le retrouve par son SID.
        let group = account_of(if new.admin { ADMINS } else { USERS }).ok_or(tr!("Groupe d'utilisateurs introuvable.", "User group not found."))?.1;
        let code = NetLocalGroupAddMembers(PCWSTR::null(), &HSTRING::from(group), 0, &member as *const _ as *const u8, 1);
        if code == 1378 { Ok(()) } else { net(code, tr!("Ajout du compte à son groupe", "Adding the account to its group")) }
    }
}

pub fn rename_computer(name: &str) -> Res<()> {
    unsafe {
        SetComputerNameExW(ComputerNamePhysicalNetBIOS, &HSTRING::from(name))
            .and_then(|_| SetComputerNameExW(ComputerNamePhysicalDnsHostname, &HSTRING::from(name)))
            .map_err(|e| trf!("Changement du nom de l'ordinateur : {}", "Renaming the computer: {}", e.message()))
    }
}

pub fn join_domain(domain: &str, user: &str, password: &str) -> Res<()> {
    let options = NETSETUP_JOIN_DOMAIN | NETSETUP_ACCT_CREATE | NETSETUP_DOMAIN_JOIN_IF_JOINED;
    let code = unsafe {
        NetJoinDomain(PCWSTR::null(), &HSTRING::from(domain), PCWSTR::null(), &HSTRING::from(user), &HSTRING::from(password), options)
    };
    net(code, tr!("Ajout de l'ordinateur au domaine", "Joining the computer to the domain"))
}

pub fn restart() {
    let _ = windows_program(r"System32\shutdown.exe").args(["/r", "/t", "5"]).creation_flags(NO_WINDOW).spawn();
}

// ---------------------------------------------------------------- profil ouvert

/// Copies du registre d'un profil ouvert, demandées à Windows quand le cliché du disque est impossible.
/// Chaque chemin relatif au profil va avec sa copie provisoire, effacée à la fin.
#[derive(Default)]
pub struct SavedHives(pub Vec<(&'static str, PathBuf)>);

impl SavedHives {
    /// Demande les droits administrateur.
    pub fn save(sid: &str) -> Res<Self> {
        let mut saved = Self::default();
        for (key, rel) in [(sid.to_string(), "NTUSER.DAT"), (format!("{sid}_Classes"), r"AppData\Local\Microsoft\Windows\UsrClass.dat")] {
            let key = hku().open_subkey(&key).map_err(|e| trf!("Registre du profil : {e}", "Profile registry: {e}"))?;
            let copy = std::env::temp_dir().join(format!("openwizz-{}-{}.hive", std::process::id(), saved.0.len()));
            let _ = std::fs::remove_file(&copy); // Windows refuse d'écrire sur un fichier existant
            saved.0.push((rel, copy.clone()));
            check(unsafe { RegSaveKeyExW(raw(&key), &HSTRING::from(copy.as_os_str()), None, REG_LATEST_FORMAT) }, tr!("Copie du registre du profil", "Copying the profile registry"))?;
        }
        Ok(saved)
    }
}

impl Drop for SavedHives {
    fn drop(&mut self) {
        self.0.iter().for_each(|(_, copy)| _ = std::fs::remove_file(copy));
    }
}

// ---------------------------------------------------------------- cliché instantané du disque

/// Lettre du disque, comme `C:` ; rien pour un partage réseau.
pub fn drive_of(path: &Path) -> Option<String> {
    let text = path.to_string_lossy();
    text.get(..2).filter(|d| d.ends_with(':') && d.as_bytes()[0].is_ascii_alphabetic()).map(str::to_uppercase)
}

/// Cliché VSS : une copie figée du disque, où les fichiers ouverts restent lisibles. Supprimé à la fin.
pub struct Shadow {
    id: String,
    device: String,
    drive: String,
}

fn powershell(script: &str) -> Res<String> {
    let mut command = windows_program(r"System32\WindowsPowerShell\v1.0\powershell.exe");
    // Seulement les modules de Windows : ceux de PowerShell 7 ou d'un dossier personnel viendraient sinon du terminal.
    let modules = Path::new(command.get_program()).with_file_name("Modules");
    let out = command
        .env("PSModulePath", modules)
        .args(["-NoProfile", "-NonInteractive", "-Command", script])
        .creation_flags(NO_WINDOW)
        .output()
        .map_err(|e| e.to_string())?;
    if out.status.success() {
        Ok(String::from_utf8_lossy(&out.stdout).trim().to_string())
    } else {
        Err(String::from_utf8_lossy(&out.stderr).trim().to_string())
    }
}

impl Shadow {
    /// `drive` vient de `drive_of`.
    pub fn create(drive: &str) -> Res<Self> {
        let out = powershell(&format!(
            "$ErrorActionPreference='Stop';\
             $r=Invoke-CimMethod -ClassName Win32_ShadowCopy -MethodName Create -Arguments @{{Volume='{drive}\\';Context='ClientAccessible'}};\
             if($r.ReturnValue -ne 0){{throw \"code $($r.ReturnValue)\"}};\
             $s=Get-CimInstance Win32_ShadowCopy -Filter \"ID='$($r.ShadowID)'\";\"$($s.ID)|$($s.DeviceObject)\""
        ))?;
        let (id, device) = out.split_once('|').ok_or(tr!("réponse inattendue de Windows", "unexpected answer from Windows"))?;
        Ok(Self { id: id.into(), device: device.into(), drive: drive.into() })
    }

    /// Chemin du même fichier dans le cliché ; rien s'il est sur un autre disque.
    pub fn map(&self, path: &Path) -> Option<PathBuf> {
        (drive_of(path)? == self.drive).then(|| format!("{}{}", self.device, &path.to_string_lossy()[2..]).into())
    }
}

impl Drop for Shadow {
    fn drop(&mut self) {
        let _ = powershell(&format!("Get-CimInstance Win32_ShadowCopy -Filter \"ID='{}'\" | Remove-CimInstance", self.id));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn sids_round_trip_and_patch() {
        let (a, b) = ("S-1-5-21-1-2-3-1001", "S-1-12-1-4-5-6-7");
        let (old, new) = (Sid::parse(a).unwrap(), Sid::parse(b).unwrap());
        assert_eq!(old.to_string(), a);
        assert_eq!(old.0.len(), new.0.len());
        let mut buffer = [vec![9; 8], old.0.clone(), vec![7; 4]].concat();
        assert!(patch(&mut buffer, &old.0, &new.0));
        assert_eq!(buffer, [vec![9; 8], new.0.clone(), vec![7; 4]].concat());
        assert!(!patch(&mut buffer, &old.0, &new.0));
    }

    #[test]
    fn shell_folders_follow_the_profile() {
        // Ruche privée dans un fichier temporaire : le registre de l'ordinateur n'est pas touché.
        let file = std::env::temp_dir().join(format!("pe-ruche-{}.dat", std::process::id()));
        {
            let root = RegKey::load_app_key(&file, true).unwrap();
            let folders = r"Software\Microsoft\Windows\CurrentVersion\Explorer\Shell Folders";
            let (key, _) = root.create_subkey(folders).unwrap();
            key.set_value("Personal", &r"C:\Users\old\Documents").unwrap();
            key.set_value("Common", &r"C:\ProgramData").unwrap();
            let (user, _) = root.create_subkey(folders.replace("Shell Folders", "User Shell Folders")).unwrap();
            for (name, text) in [("Personal", r"C:\Users\old\OneDrive\Documents"), ("Desktop", r"%USERPROFILE%\Desktop")] {
                let mut value = winreg::types::ToRegValue::to_reg_value(&text);
                value.vtype = REG_EXPAND_SZ;
                user.set_raw_value(name, &value).unwrap();
            }
            let (fonts, _) = root.create_subkey(r"Software\Microsoft\Windows NT\CurrentVersion\Fonts").unwrap();
            fonts.set_value("Ma police", &r"C:\Users\old\AppData\Local\Microsoft\Windows\Fonts\a.ttf").unwrap();
            move_shell_folders(&root, r"C:\Users\old", Path::new(r"C:\Users\neuf"));
            assert_eq!(fonts.get_value::<String, _>("Ma police").unwrap(), r"C:\Users\neuf\AppData\Local\Microsoft\Windows\Fonts\a.ttf");
            assert_eq!(user.get_value::<String, _>("Personal").unwrap(), r"C:\Users\neuf\OneDrive\Documents");
            assert_eq!(user.get_value::<String, _>("Desktop").unwrap(), r"%USERPROFILE%\Desktop");
            assert!(user.get_raw_value("Personal").unwrap().vtype == REG_EXPAND_SZ);
            assert_eq!(key.get_value::<String, _>("Personal").unwrap(), r"C:\Users\neuf\Documents");
            assert_eq!(key.get_value::<String, _>("Common").unwrap(), r"C:\ProgramData");
        }
        for ext in ["dat", "dat.LOG1", "dat.LOG2"] {
            let _ = std::fs::remove_file(file.with_extension(ext));
        }
    }

    #[test]
    fn only_keys_that_keep_the_old_account_are_reported() {
        // Windows ne laisse pas changer les droits d'une ruche privée : clé volatile, effacée à la fin ou au redémarrage.
        let place = format!(r"Software\OpenWizz-essai-{}", std::process::id());
        let user = RegKey::predef(HKEY_CURRENT_USER);
        let (root, _) = user.create_subkey_with_options_flags(&place, REG_OPTION_VOLATILE, KEY_ALL_ACCESS).unwrap();
        let protect = |name: &str, rights: &str| unsafe {
            let (key, _) = root.create_subkey_with_options_flags(name, REG_OPTION_VOLATILE, WRITE_DAC_OWNER & !0x0008_0000).unwrap();
            let mut descriptor = PSECURITY_DESCRIPTOR::default();
            ConvertStringSecurityDescriptorToSecurityDescriptorW(&HSTRING::from(rights), SDDL_REVISION_1, &mut descriptor, None).unwrap();
            assert!(RegSetKeySecurity(raw(&key), DACL_SECURITY_INFORMATION, descriptor) == ERROR_SUCCESS);
            LocalFree(Some(HLOCAL(descriptor.0)));
        };
        let (old, new) = ("S-1-5-21-1-2-3-1001", "S-1-5-21-1-2-3-1002");
        // Réservée à Windows sans mentionner le compte, puis lisible par l'ancien compte, puis fermée à tous.
        protect("windows", "D:P(A;;KR;;;WD)");
        protect("compte", &format!("D:P(A;;KR;;;WD)(A;;KR;;;{old})"));
        protect("fermee", "D:P");
        enable_privileges();
        let mut left = vec![];
        replace_sid(&root, "", &Sid::parse(old).unwrap().0, &Sid::parse(new).unwrap().0, &mut left);
        left.sort();
        ["windows", "compte", "fermee"].iter().for_each(|name| protect(name, "D:(A;;KA;;;WD)"));
        user.delete_subkey_all(&place).unwrap();
        let expected: &[&str] = if is_admin() { &[] } else { &["compte", "fermee"] };
        assert_eq!(left, expected);
    }

    #[test]
    fn open_registry_is_saved() {
        // Windows réserve cette copie aux administrateurs.
        let Some(open) = known_profiles().into_iter().find(|p| p.loaded && p.sid.len() > 20 && is_admin()) else { return };
        enable_privileges();
        let saved = SavedHives::save(&open.sid).unwrap();
        let copies: Vec<PathBuf> = saved.0.iter().map(|s| s.1.clone()).collect();
        assert!(copies.len() == 2 && copies.iter().all(|c| std::fs::read(c).unwrap().starts_with(b"regf")));
        drop(saved);
        assert!(!copies.iter().any(|c| c.exists()));
    }

    /// Chemin de la DLL de ce nom chargée par ce programme.
    fn loaded_from(name: &str) -> String {
        use windows::Win32::System::LibraryLoader::{GetModuleFileNameW, LoadLibraryW};
        let mut path = [0u16; 1024];
        unsafe { GetModuleFileNameW(Some(LoadLibraryW(&HSTRING::from(name)).unwrap()), &mut path) };
        text_of(&path).to_lowercase()
    }

    #[test]
    fn files_next_to_the_app_are_never_run() {
        let system = windows_program("System32").get_program().to_string_lossy().to_lowercase();
        // Une au démarrage, l'autre pendant l'exécution.
        let dlls = ["userenv.dll", "msimg32.dll"];
        if std::env::var_os("OW_DLL").is_some() {
            only_windows_dlls();
            dlls.iter().for_each(|d| assert!(loaded_from(d).starts_with(&system), "{}", loaded_from(d)));
            return;
        }
        for program in ["explorer.exe", r"System32\shutdown.exe", r"System32\WindowsPowerShell\v1.0\powershell.exe"] {
            assert!(Path::new(windows_program(program).get_program()).is_file(), "{program}");
        }
        // Le même essai, relancé depuis un dossier où des copies attendent à côté du programme.
        let dir = std::env::temp_dir().join(format!("ow-dll-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::copy(std::env::current_exe().unwrap(), dir.join("app.exe")).unwrap();
        dlls.iter().for_each(|d| _ = std::fs::copy(Path::new(&system).join(d), dir.join(d)).unwrap());
        let out = Command::new(dir.join("app.exe")).args(["files_next_to", "--nocapture"]).env("OW_DLL", "1").output().unwrap();
        let _ = std::fs::remove_dir_all(&dir);
        let text = String::from_utf8_lossy(&out.stdout) + String::from_utf8_lossy(&out.stderr);
        assert!(out.status.success() && text.contains("1 passed"), "{text}");
    }

    #[test]
    fn a_new_profile_folder_is_private_from_the_start() {
        let base = std::env::temp_dir().join(format!("ow-prive-{}", std::process::id()));
        std::fs::create_dir_all(&base).unwrap();
        // Comme `C:\Users` : tout le monde peut lire ce qu'on y crée.
        assert!(windows_program(r"System32\icacls.exe").arg(&base).args(["/grant", "*S-1-1-0:(OI)(CI)RX"]).output().unwrap().status.success());
        let me = sid_of(&std::env::var("USERDOMAIN").unwrap(), &std::env::var("USERNAME").unwrap()).unwrap();
        create_private_folder(&base.join("neuf"), &me).unwrap();
        assert!(create_private_folder(&base.join("neuf"), &me).is_err(), "un dossier déjà là n'est jamais repris");
        std::fs::create_dir(base.join("ordinaire")).unwrap();
        let rights = |folder: &str| {
            let file = base.join(folder).join("a.txt");
            std::fs::write(&file, b"x").unwrap();
            powershell(&format!("(Get-Acl -LiteralPath '{}').Sddl", file.display())).unwrap()
        };
        let (open, private) = (rights("ordinaire"), rights("neuf"));
        let _ = std::fs::remove_dir_all(&base);
        assert!(open.contains(";;;WD)"), "{open}");
        assert!(!private.contains(";;;WD)") && private.matches("(A;").count() == 3, "{private}");
    }

    #[test]
    fn system_drive_is_listed() {
        let root = format!("{}\\", std::env::var("SystemDrive").unwrap());
        let drives = drives();
        let drive = drives.iter().find(|d| d.root == root).unwrap();
        assert!(drive.free > 0 && drive.free < drive.total && !drive.fat32);
        assert!(!is_fat32(&std::env::temp_dir()) && !is_cloud(&std::env::temp_dir()) && free_memory() > 0);
    }

    #[test]
    fn moved_folders_are_noticed() {
        let joe = Path::new(r"C:\Users\joe");
        for inside in [r"%USERPROFILE%\Documents", r"%UserProfile%\OneDrive\Bureau", r"c:\users\JOE\Documents"] {
            assert!(!is_outside(inside, joe), "{inside}");
        }
        for outside in [r"D:\Documents", r"C:\Users\joel\Documents", r"\\serveur\joe"] {
            assert!(is_outside(outside, joe), "{outside}");
        }
    }

    #[test]
    fn path_prefix_is_whole_folders_only() {
        assert_eq!(strip_path_prefix(r"C:\Users\Joe\Music", r"c:\users\joe"), Some(r"\Music"));
        assert_eq!(strip_path_prefix(r"C:\Users\Joey", r"C:\Users\Joe"), None);
        assert_eq!(strip_path_prefix(r"C:\Users\Joe", ""), None);
    }
}
