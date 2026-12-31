//! Les deux grandes opérations, de bout en bout : sauvegarder un profil, et le remettre en place.

use crate::archive::{self, Action, Archive, Manifest, PackOptions, Place, Plan, Target};
use crate::format;
use crate::job::{Job, Report};
use crate::scan::{self, Profile};
use crate::settings::{Compression, Settings, parse_include};
use crate::volumes::VOLUME_SIZE;
use crate::win::{self, HiveChange, KnownProfile, NewAccount, SavedHives, Shadow};
use std::collections::BTreeSet;
use std::path::{Path, PathBuf};

type Res<T> = Result<T, String>;

const HIDDEN: u32 = 0x2;
const SYSTEM: u32 = 0x4;
const READ_ONLY: u32 = 0x1;

// ---------------------------------------------------------------- sauvegarde

pub struct Backup {
    pub profile: Profile,
    pub settings: Settings,
    /// Dossiers décochés dans l'analyse, relatifs au profil.
    pub excluded: Vec<String>,
    pub dest: PathBuf,
    pub password: Option<String>,
    /// Met à jour l'archive `dest` au lieu d'en créer une.
    pub update: bool,
}

/// Archive à mettre à jour, si elle vient bien de ce profil et de cette application.
fn updatable(b: &Backup) -> Res<Archive> {
    let refuse = |text: &str| Err(trf!("{text} Fais plutôt une sauvegarde complète.", "{text} Make a full backup instead."));
    if crate::volumes::base_path(&b.dest) != b.dest {
        return refuse(tr!("Une archive découpée en morceaux ne peut pas être mise à jour.", "An archive split into parts can't be updated."));
    }
    let old = match Archive::open(&b.dest, b.password.as_deref()) {
        Ok(a) => a,
        Err(archive::OpenError::NeedPassword) => return Err(tr!("Cette archive est protégée : coche « Protéger par un mot de passe » et écris son mot de passe actuel.", "This archive is protected: tick “Protect with a password” and enter its current password.").into()),
        Err(archive::OpenError::WrongPassword) => return Err(tr!("Ce n'est pas le mot de passe de cette archive.", "This isn't the archive's password.").into()),
        Err(archive::OpenError::Other(e)) => return Err(e),
    };
    let m = &old.manifest;
    let same_account = b.profile.sid.as_ref().is_some_and(|s| *s == m.sid);
    let same_folder = m.computer == win::computer_name() && scan::same_path(Path::new(&m.profile_path), &b.profile.path);
    match () {
        _ if m.legacy => refuse(tr!("Cette archive vient de l'ancienne application.", "This archive comes from the previous app.")),
        _ if !same_account && !same_folder => refuse(tr!("Cette archive vient d'un autre profil.", "This archive comes from another profile.")),
        _ if !old.encrypted && b.password.is_some() => refuse(tr!("Cette archive n'est pas protégée par un mot de passe, et une mise à jour ne peut pas la protéger.", "This archive isn't password-protected, and an update can't protect it.")),
        _ => Ok(old),
    }
}

pub fn backup(b: &Backup, job: &Job) -> Res<Report> {
    let source = &b.profile.path;
    job.step(tr!("Préparation", "Preparing"), 0);
    let old = if b.update { Some(updatable(b)?) } else { None };
    let folders: Vec<PathBuf> = std::iter::once(source.clone()).chain(b.settings.include.iter().map(|i| parse_include(i).0)).collect();
    let mut shadows = vec![];
    let mut hives = SavedHives::default();
    if win::is_admin() {
        win::enable_privileges();
        // Les dossiers en plus peuvent être sur d'autres disques que le profil.
        for drive in folders.iter().filter_map(|f| win::drive_of(f)).collect::<BTreeSet<_>>() {
            match Shadow::create(&drive) {
                Ok(s) => shadows.push(s),
                Err(e) => job.warn(trf!("Copie figée du disque {drive} impossible, les fichiers ouverts peuvent manquer ({e})", "Couldn't take a snapshot of drive {drive}, so open files may be missing ({e})")),
            }
        }
        if let Some(sid) = b.profile.sid.as_deref().filter(|s| win::is_loaded(s) && !shadows.iter().any(|s| s.map(source).is_some())) {
            match SavedHives::save(sid) {
                Ok(h) => hives = h,
                Err(e) => job.warn(e),
            }
        }
    } else {
        job.info(tr!("Sans droits administrateur : les fichiers ouverts par d'autres programmes peuvent manquer.", "Without administrator rights, files open in other programs may be missing."));
    }
    let map = |p: &Path| shadows.iter().find_map(|s| s.map(p)).unwrap_or_else(|| p.to_path_buf());
    let one_at_a_time = folders.iter().any(|f| win::spins(f));
    if one_at_a_time {
        job.info(tr!("Disque dur : les fichiers sont lus l'un après l'autre.", "Hard drive: files are read one after another."));
    }

    job.step(tr!("Recherche des fichiers", "Finding files"), 0);
    let inv = scan::inventory(source, &b.settings, &b.excluded, &map, job)?;
    for text in &inv.unreadable {
        job.warn(text);
    }
    if inv.online_only > 0 {
        job.warn(trf!("{} en ligne seulement (OneDrive) : non copiés, ils restent dans le nuage.", "{} online only (OneDrive): not copied, still in the cloud.", format::count(inv.online_only, tr!("fichier", "file"))));
    }
    let total = inv.bytes();
    // Une mise à jour n'écrit que les changements : sa taille n'est pas encore connue.
    if let Some(free) = win::free_space(&b.dest)
        && free < total
        && !b.update
    {
        let text = trf!("{} libres sur la destination pour {} à copier.", "{} free on the destination, {} to copy.", format::size(free), format::size(total));
        if b.settings.compression == Compression::None {
            return Err(trf!("Place insuffisante : {text}", "Not enough space: {text}"));
        }
        job.warn(trf!("La place risque de manquer : {text}", "Space may run out: {text}"));
    }

    let split = b.settings.split || (total > VOLUME_SIZE && win::is_fat32(&b.dest));
    if split && !b.settings.split {
        job.info(tr!("Ce disque (FAT32) refuse les fichiers de plus de 4 Go : l'archive est découpée en morceaux.", "This drive (FAT32) can't hold files over 4 GB, so the archive is split into parts."));
    }

    let apps = if b.settings.take_apps && crate::software::available() {
        job.step(tr!("Liste des applications", "Listing apps"), 0);
        let list = crate::software::export(job).unwrap_or_else(|e| {
            // Une liste manquante ne vaut pas une sauvegarde perdue.
            job.info(trf!("Liste des applications non faite : {e}", "Apps not listed: {e}"));
            vec![]
        });
        job.check()?;
        list
    } else {
        vec![]
    };
    let machine = crate::system::collect(b.profile.sid.as_deref(), b.settings.take_wifi, b.settings.take_devices, job);

    job.step(tr!("Création de l'archive", "Creating the archive"), total);
    let system = std::env::var("SystemRoot").unwrap_or_default().to_lowercase();
    // Les images de Windows existent déjà sur l'autre ordinateur, et celles du profil sont déjà dans l'archive.
    let wallpaper = b.profile.sid.as_deref().and_then(win::wallpaper).filter(|w| {
        let w = w.to_string_lossy().to_lowercase();
        !w.starts_with(&system) && !w.starts_with(&source.to_string_lossy().to_lowercase())
    });
    let manifest = Manifest {
        os: win::windows_version(),
        domain: b.profile.domain.clone(),
        user: b.profile.user.clone(),
        sid: b.profile.sid.clone().unwrap_or_default(),
        computer: win::computer_name(),
        profile_path: source.to_string_lossy().into(),
        extras: b.settings.include.clone(),
        apps,
        machine,
        ..Default::default()
    };
    let (apps, wifi) = (manifest.apps.len() as u64, manifest.machine.wifi.len() as u64);
    let options = PackOptions {
        dest: b.dest.clone(),
        password: b.password.clone(),
        compression: b.settings.compression,
        volume: (split && !b.update).then_some(VOLUME_SIZE),
        one_at_a_time,
        hives,
    };
    if let Some(old) = old {
        let filtered = inv.filtered;
        let caches = inv.caches_skipped;
        let done = archive::update(&old, inv, manifest, wallpaper.as_deref(), &options, b.settings.verify, job)?;
        let m = &done.manifest;
        let mut facts = vec![
            (tr!("Fichiers ajoutés ou modifiés", "Files added or changed").to_string(), format::number(done.written)),
            (tr!("Fichiers inchangés", "Files unchanged").into(), format::number(done.kept)),
            (tr!("Fichiers retirés", "Files removed").into(), format::number(done.removed)),
            (tr!("Taille de l'archive", "Archive size").into(), format::size(done.archive_bytes)),
            (tr!("Dont anciennes versions", "Including old versions").into(), format::size(m.stale)),
        ];
        facts.extend(left_out(caches, filtered, m, apps, wifi, job));
        if m.stale > done.archive_bytes / 2 {
            job.info(tr!("Plus de la moitié de l'archive est occupée par d'anciennes versions : une sauvegarde complète la réduirait.", "More than half of the archive is taken up by old versions: a full backup would shrink it."));
        }
        return Ok(Report { title: tr!("Sauvegarde mise à jour", "Backup updated").into(), facts, path: Some(b.dest.clone()), warnings: job.warnings(), restart: false });
    }
    let packed = archive::pack(&inv, manifest, wallpaper.as_deref(), &options, job)?;
    drop(shadows);

    // Vérifiée avant de prendre sa place : une archive ratée n'efface jamais la précédente.
    let result = Archive::open(&packed.writer.part_base(), b.password.as_deref()).map_err(|_| tr!("L'archive écrite ne se relit pas.", "The new archive can't be read back."))?;
    if !result.has_registry {
        job.warn(tr!("Les réglages Windows du profil sont verrouillés et n'ont pas été copiés : cette archive peut être fusionnée ou extraite, mais pas devenir un nouveau profil. Relance en administrateur pour les inclure.", "The profile's Windows settings are locked and weren't copied. You can merge or extract this archive, but not create a new profile from it. Restart as administrator to include them."));
    }
    if b.settings.verify {
        job.step(tr!("Vérification de l'archive", "Checking the archive"), packed.manifest.bytes);
        let bad = result.verify(job)?;
        if !bad.is_empty() {
            return Err(trf!("L'archive est abîmée ({}). Le disque de destination est peut-être défaillant : recommence sur un autre disque.", "The archive is damaged ({}). The destination drive may be failing: try again on another drive.", bad[0]));
        }
    }
    drop(result);
    let files = packed.writer.commit().map_err(|e| trf!("Mise en place de l'archive : {e}", "Saving the archive: {e}"))?;
    let mut facts = vec![
        (tr!("Fichiers copiés", "Files copied").to_string(), format::number(packed.manifest.files)),
        (tr!("Données", "Data").into(), format::size(packed.manifest.bytes)),
        (tr!("Taille de l'archive", "Archive size").into(), format::size(packed.bytes)),
        (tr!("Vérification", "Check").into(), if b.settings.verify { tr!("réussie", "passed") } else { tr!("non demandée", "not requested") }.into()),
    ];
    if files.len() > 1 {
        facts.push((tr!("Morceaux", "Parts").into(), files.len().to_string()));
    }
    facts.extend(left_out(inv.caches_skipped, inv.filtered, &packed.manifest, apps, wifi, job));
    Ok(Report { title: tr!("Profil sauvegardé", "Profile backed up").into(), facts, path: files.first().cloned(), warnings: job.warnings(), restart: false })
}

/// Fin commune des deux comptes rendus : ce qui est resté de côté, et ce qui s'ajoute au profil.
fn left_out(caches: u64, filtered: u64, m: &Manifest, apps: u64, wifi: u64, job: &Job) -> Vec<(String, String)> {
    for name in &m.skipped {
        job.info(trf!("Laissé de côté : {name}", "Left out: {name}"));
    }
    [
        (caches, tr!("Caches laissés de côté", "Caches left out"), format::size(caches)),
        (filtered, tr!("Types de fichiers laissés de côté", "File types left out"), format::size(filtered)),
        (m.skipped.len() as u64, tr!("Fichiers verrouillés laissés de côté", "Locked files left out"), format::number(m.skipped.len() as u64)),
        (apps, tr!("Applications listées", "Apps listed"), format::number(apps)),
        (wifi, tr!("Réseaux Wi-Fi", "Wi-Fi networks"), format::number(wifi)),
    ]
    .into_iter()
    .filter(|f| f.0 > 0)
    .map(|f| (f.1.into(), f.2))
    .collect()
}

// ---------------------------------------------------------------- suppression

/// Dossier à effacer. Refuse tout profil dont la session est ouverte, donc celui de la personne connectée.
fn deletable<'a>(sid: &str, known: &'a [KnownProfile]) -> Res<&'a Path> {
    let target = known.iter().find(|k| k.sid == sid).ok_or(tr!("Windows ne connaît pas ce profil.", "Windows doesn't know this profile."))?;
    if target.loaded {
        return Err(tr!("Ce profil est ouvert en ce moment : il ne peut pas être supprimé.", "This profile is in use, so it can't be deleted.").into());
    }
    // Après un passage vers un domaine, deux comptes partagent parfois un dossier : l'effacer viderait aussi l'autre.
    let lower = |p: &Path| PathBuf::from(p.to_string_lossy().to_lowercase());
    if known.iter().any(|k| k.sid != sid && lower(&k.path).starts_with(lower(&target.path))) {
        return Err(tr!("Un autre compte utilise ce même dossier : il ne peut pas être supprimé.", "Another account uses the same folder, so it can't be deleted.").into());
    }
    Ok(&target.path)
}

pub fn delete_profile(sid: &str, job: &Job) -> Res<Report> {
    if !win::is_admin() {
        return Err(tr!("Il faut les droits administrateur pour supprimer un profil.", "Deleting a profile requires administrator rights.").into());
    }
    job.step(tr!("Suppression du profil", "Deleting the profile"), 0);
    // Relu maintenant : une session a pu s'ouvrir depuis l'affichage de la liste.
    let known = win::known_profiles();
    let folder = deletable(sid, &known)?;
    win::enable_privileges();
    let mut facts = vec![(tr!("Dossier", "Folder").into(), folder.display().to_string())];
    // Le compte d'abord : si Windows refuse, aucun fichier n'est perdu, et personne ne peut plus s'y connecter.
    if let Some((domain, user)) = win::account_of(sid) {
        if win::delete_account(&domain, &user, sid)? {
            job.info(trf!("Compte « {user} » supprimé.", "Account “{user}” deleted."));
            facts.push((tr!("Compte supprimé", "Account deleted").into(), user));
        } else {
            job.warn(trf!("Le compte {domain}\\{user} reste : il appartient à un domaine ou à Windows.", "The account {domain}\\{user} stays: it belongs to a domain or to Windows."));
        }
    }
    win::delete_profile(sid)?;
    if folder.exists() {
        job.warn(trf!("Il reste des fichiers dans {}", "Some files are left in {}", folder.display()));
    }
    Ok(Report { title: tr!("Profil supprimé", "Profile deleted").into(), facts, path: None, warnings: job.warnings(), restart: false })
}

// ---------------------------------------------------------------- restauration

#[derive(Clone, Default)]
pub struct Account {
    /// Vide pour un compte de cet ordinateur.
    pub domain: String,
    pub user: String,
    /// Créer ce compte s'il n'existe pas.
    pub create: Option<NewAccount>,
    pub default_logon: bool,
    pub rename: Option<String>,
    /// Utilisateur et mot de passe autorisés à joindre l'ordinateur au domaine.
    pub join: Option<(String, String)>,
}

#[derive(Clone)]
pub enum Mode {
    /// Devient le profil Windows d'un compte.
    NewProfile(Account),
    /// Complète un profil existant.
    Merge(PathBuf),
    /// Sort simplement les fichiers dans un dossier.
    Extract(PathBuf),
}

pub struct Restore {
    pub archive: Archive,
    pub mode: Mode,
    pub overwrite: bool,
    pub extras_aside: bool,
    /// Un oui ou un non par élément de l'archive ; `None` pour tout prendre.
    pub chosen: Option<Vec<bool>>,
}

/// Nom de dossier libre : `nom`, `nom.DOMAINE`, puis `nom.DOMAINE.000`…
pub fn new_folder(base: &Path, domain: &str, user: &str) -> Res<PathBuf> {
    let domain = if win::is_local(domain) { win::computer_name() } else { domain.to_string() };
    let suffix = domain.split('.').next().unwrap_or_default().to_uppercase();
    let numbered = (0..1000).map(|i| format!("{user}.{suffix}.{i:03}"));
    [user.to_string(), format!("{user}.{suffix}")]
        .into_iter()
        .chain(numbered)
        .map(|name| base.join(name))
        .find(|p| p.symlink_metadata().is_err())
        .ok_or_else(|| tr!("Aucun nom de dossier libre pour ce profil.", "No free folder name for this profile.").into())
}

/// Le nom sert aussi de nom de dossier : il ne doit rien contenir qui mène ailleurs.
pub fn valid_user(name: &str) -> Res<()> {
    let bad = name.trim().is_empty()
        || name.trim() != name
        || name.ends_with('.')
        || name.chars().count() > 64
        || name.contains(|c: char| c.is_control() || "\"/\\[]:;|=,+*?<>@".contains(c));
    if bad { Err(tr!("Ce nom d'utilisateur n'est pas accepté par Windows.", "Windows doesn't accept this user name.").into()) } else { Ok(()) }
}

pub fn valid_computer(name: &str) -> Res<()> {
    let ok = (1..=15).contains(&name.len())
        && name.chars().all(|c| c.is_ascii_alphanumeric() || c == '-')
        && !name.chars().all(|c| c.is_ascii_digit())
        && !name.starts_with('-')
        && !name.ends_with('-');
    if ok { Ok(()) } else { Err(tr!("Nom d'ordinateur : 15 lettres, chiffres ou tirets au plus, et pas seulement des chiffres.", "Computer name: up to 15 letters, digits or hyphens, and not digits only.").into()) }
}

impl Restore {
    fn target(&self) -> Res<Target> {
        let (profile, merge) = match &self.mode {
            Mode::NewProfile(a) => (new_folder(&win::profiles_directory(), &a.domain, &a.user)?, false),
            Mode::Merge(p) => (p.clone(), true),
            Mode::Extract(p) => (p.clone(), false),
        };
        let extras_aside = self.extras_aside || matches!(self.mode, Mode::Extract(_));
        // Pour un nouveau profil, l'écran ne propose pas d'écraser : les dossiers en plus déjà là sont gardés.
        let overwrite = self.overwrite && !matches!(self.mode, Mode::NewProfile(_));
        Ok(Target { profile, merge, overwrite, extras_aside })
    }

    fn plan_for(&self, target: &Target) -> Plan {
        archive::plan(&self.archive, target, self.chosen.as_deref())
    }

    /// Ce que ferait la restauration, sans rien écrire.
    pub fn simulate(&self) -> Res<Plan> {
        Ok(self.plan_for(&self.target()?))
    }

    pub fn run(&self, job: &Job) -> Res<Report> {
        match &self.mode {
            Mode::NewProfile(account) => self.run_new(account, job),
            Mode::Merge(path) | Mode::Extract(path) => {
                if win::is_admin() {
                    win::enable_privileges();
                }
                if matches!(self.mode, Mode::Merge(_)) && !path.is_dir() {
                    return Err(tr!("Le profil à compléter est introuvable.", "The profile to add files to can't be found.").into());
                }
                let (plan, failed) = self.write(&self.target()?, job)?;
                let title = if matches!(self.mode, Mode::Merge(_)) { tr!("Profil complété", "Files added to the profile") } else { tr!("Fichiers extraits", "Files extracted") };
                Ok(report(title, &plan, failed, path, job))
            }
        }
    }

    fn write(&self, target: &Target, job: &Job) -> Res<(Plan, usize)> {
        job.step(tr!("Comparaison avec le disque", "Comparing with the drive"), 0);
        let plan = self.plan_for(target);
        if let Some(free) = win::free_space(&target.profile)
            && free < plan.bytes
        {
            return Err(trf!("Place insuffisante : il faut {} et il reste {}.", "Not enough space: {} needed, {} available.", format::size(plan.bytes), format::size(free)));
        }
        if plan.moved > 0 {
            job.warn(trf!("{} dans « Transferred Documents » : leur dossier d'origine est un lien qui mène hors du profil.", "{} put in “Transferred Documents”: their original folder is a link that leads outside the profile.", format::count(plan.moved, tr!("fichier rangé", "file"))));
        }
        job.step(tr!("Copie des fichiers", "Copying files"), plan.bytes);
        let failed = archive::extract(&self.archive, &plan, job)?;
        for step in plan.steps.iter().filter(|s| s.action != Action::Keep) {
            // Le zip ne garde pas les attributs : ceux-ci donnent leurs icônes et leurs noms aux dossiers.
            if step.dest.file_name().is_some_and(|n| n.eq_ignore_ascii_case("desktop.ini")) {
                win::set_attributes(&step.dest, HIDDEN | SYSTEM);
                step.dest.parent().inspect(|p| win::set_attributes(p, READ_ONLY));
            }
        }
        Ok((plan, failed))
    }

    fn run_new(&self, account: &Account, job: &Job) -> Res<Report> {
        if !win::is_admin() {
            return Err(tr!("Il faut les droits administrateur pour créer un profil Windows.", "Creating a Windows profile requires administrator rights.").into());
        }
        if !self.archive.has_registry {
            return Err(tr!("Cette archive ne contient pas les réglages Windows du profil. Choisis plutôt « Compléter un profil » ou « Extraire ».", "This archive doesn't contain the profile's Windows settings. Choose “Add to a profile” or “Extract to a folder” instead.").into());
        }
        valid_user(&account.user)?;
        if let Some(name) = &account.rename {
            valid_computer(name)?;
        }
        win::enable_privileges();
        let manifest = &self.archive.manifest;
        let local = win::is_local(&account.domain);
        let mut restart = false;
        if let (false, Some((user, password))) = (local, &account.join) {
            job.step(tr!("Ajout de l'ordinateur au domaine", "Joining the computer to the domain"), 0);
            win::join_domain(&account.domain, user, password)?;
            restart = true;
        }
        job.step(tr!("Recherche du compte", "Finding the account"), 0);
        let domain = if local { win::computer_name() } else { account.domain.clone() };
        let sid = match win::sid_of(&domain, &account.user) {
            Some(sid) => sid,
            None if local => {
                let new = account.create.as_ref().ok_or(tr!("Ce compte n'existe pas sur cet ordinateur.", "This account doesn't exist on this computer."))?;
                win::create_account(&account.user, new)?;
                job.info(trf!("Compte « {} » créé.", "Account “{}” created.", account.user));
                win::sid_of(&domain, &account.user).ok_or(tr!("Le compte créé est introuvable.", "The new account can't be found."))?
            }
            // Hors ligne, un compte de domaine garde le même identifiant d'un ordinateur à l'autre.
            None if manifest.domain.eq_ignore_ascii_case(&domain) && manifest.user.eq_ignore_ascii_case(&account.user) && !manifest.sid.is_empty() => {
                job.warn(tr!("Le domaine ne répond pas : l'identifiant noté dans l'archive est utilisé.", "The domain isn't responding: using the ID stored in the archive."));
                manifest.sid.clone()
            }
            None => return Err(trf!("Le compte {domain}\\{} est introuvable.", "The account {domain}\\{} can't be found.", account.user)),
        };
        if win::is_loaded(&sid) {
            return Err(tr!("La session de ce compte est ouverte. Ferme-la, puis recommence depuis un autre compte.", "This account is signed in. Sign it out, then try again from another account.").into());
        }

        let target = self.target()?;
        let folder = &target.profile;
        win::create_private_folder(folder, &sid)?;
        let work = || -> Res<(Plan, usize)> {
            let done = self.write(&target, job)?;
            job.step(tr!("Adaptation du profil au compte", "Adapting the profile to the account"), 0);
            win::give_folder(folder, &sid)?;
            let wallpaper = self.archive.items.iter().find_map(|i| match &i.place {
                Place::Wallpaper(name) => Some(archive::wallpaper_path(folder, name)),
                _ => None,
            });
            let change = HiveChange {
                old_sid: Some(manifest.sid.as_str()).filter(|s| !s.is_empty()),
                new_sid: &sid,
                old_path: &manifest.profile_path,
                new_path: folder,
                wallpaper: wallpaper.as_deref(),
            };
            let left = win::adapt_registry(&change)?;
            if !left.is_empty() {
                job.warn(trf!("{} du registre n'ont pas pu être adaptées.", "Couldn't adapt {} in the registry.", format::count(left.len() as u64, tr!("clé", "key"))));
                left.iter().take(50).for_each(|key| job.info(key.clone()));
            }
            win::set_attributes(&folder.join("NTUSER.DAT"), HIDDEN | SYSTEM);
            win::set_attributes(&folder.join("AppData"), HIDDEN);
            let before = win::profile_path(&sid);
            win::register_profile(&sid, folder)?;
            if let Some(old) = before.filter(|o| o.is_dir()) {
                job.info(trf!("L'ancien dossier du compte reste sur le disque : {}", "The account's old folder is still on the drive: {}", old.display()));
            }
            Ok(done)
        };
        let (plan, failed) = work().inspect_err(|_| {
            // Ce dossier vient d'être créé ici : un profil à moitié écrit ne doit pas rester.
            let _ = std::fs::remove_dir_all(folder);
        })?;
        if account.default_logon {
            win::set_default_logon(&account.domain, &account.user, &sid).unwrap_or_else(|e| job.warn(e));
        }
        if let Some(name) = &account.rename {
            match win::rename_computer(name) {
                Ok(()) => restart = true,
                Err(e) => job.warn(e),
            }
        }
        let mut r = report(tr!("Profil installé", "Profile installed"), &plan, failed, folder, job);
        r.facts.push((tr!("Compte", "Account").into(), format!("{domain}\\{}", account.user)));
        r.restart = restart;
        Ok(r)
    }
}

fn report(title: &str, plan: &Plan, failed: usize, path: &Path, job: &Job) -> Report {
    let mut facts = vec![
        (tr!("Nouveaux fichiers", "New files").to_string(), format::number(plan.new)),
        (tr!("Fichiers remplacés", "Files replaced").into(), format::number(plan.replaced)),
        (tr!("Fichiers gardés tels quels", "Files left as they were").into(), format::number(plan.kept)),
        (tr!("Données écrites", "Data written").into(), format::size(plan.bytes)),
    ];
    if failed > 0 {
        facts.push((tr!("Fichiers en échec", "Failed files").into(), format::number(failed as u64)));
    }
    Report { title: title.into(), facts, path: Some(path.to_path_buf()), warnings: job.warnings(), restart: false }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::archive::OpenError;
    use std::fs;
    use std::io::Write;
    use std::time::{Duration, SystemTime};

    struct Temp(PathBuf);

    impl Temp {
        fn new(name: &str) -> Self {
            let dir = std::env::temp_dir().join(format!("ow-{name}-{}", std::process::id()));
            let _ = fs::remove_dir_all(&dir);
            fs::create_dir_all(&dir).unwrap();
            Self(dir)
        }

        fn put(&self, rel: &str, data: &[u8]) -> PathBuf {
            let path = self.0.join(rel);
            fs::create_dir_all(path.parent().unwrap()).unwrap();
            fs::write(&path, data).unwrap();
            path
        }
    }

    impl Drop for Temp {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.0);
        }
    }

    fn fake_profile(t: &Temp) -> Profile {
        t.put(r"Léa\NTUSER.DAT", b"regf faux registre");
        t.put(r"Léa\Documents\été à la mer.txt", "accents é à ü 日本".as_bytes());
        t.put(r"Léa\Documents\vide.txt", b"");
        t.put(r"Léa\Pictures\gros.bin", &(0..12_000_000u32).map(|i| (i * 7 % 253) as u8).collect::<Vec<_>>());
        t.put(r"Léa\Music\chanson.mp3", b"musique");
        t.put(r"Léa\AppData\Local\Temp\cache.tmp", &[0; 5000]);
        fs::create_dir_all(t.0.join(r"Léa\Dossier vide")).unwrap();
        for i in 0..1500 {
            t.put(&format!(r"Léa\Documents\Lot\{i}.txt"), format!("fichier {i}").as_bytes());
        }
        Profile { domain: "PC".into(), user: "Léa".into(), sid: None, path: t.0.join("Léa"), assigned: false, loaded: false, last_used: None }
    }

    fn save(t: &Temp, password: Option<&str>, change: impl FnOnce(&mut Settings)) -> PathBuf {
        let mut settings = Settings { exclude_types: vec![".mp3".into()], ..Default::default() };
        change(&mut settings);
        let dest = t.0.join("lea.trans.zip");
        let b = Backup { profile: fake_profile(t), settings, excluded: vec![], dest: dest.clone(), password: password.map(Into::into), update: false };
        let job = Job::new();
        let r = backup(&b, &job).unwrap();
        assert_eq!(r.warnings, 0, "{}", job.log_text());
        dest
    }

    fn open(path: &Path, password: Option<&str>) -> Archive {
        match Archive::open(path, password) {
            Ok(a) => a,
            Err(OpenError::Other(e)) => panic!("{e}"),
            Err(_) => panic!("mot de passe"),
        }
    }

    fn restore(archive: Archive, mode: Mode, overwrite: bool, aside: bool) -> Report {
        let job = Job::new();
        let r = Restore { archive, mode, overwrite, extras_aside: aside, chosen: None }.run(&job).unwrap();
        assert_eq!(r.warnings, 0, "{}", job.log_text());
        r
    }

    fn same_files(a: &Path, b: &Path) {
        for item in fs::read_dir(a).unwrap().flatten() {
            let other = b.join(item.file_name());
            if item.path().is_dir() {
                same_files(&item.path(), &other);
            } else {
                assert!(fs::read(item.path()).unwrap() == fs::read(&other).unwrap(), "{}", other.display());
                let date = |p: &Path| p.metadata().unwrap().modified().unwrap().duration_since(SystemTime::UNIX_EPOCH).unwrap().as_secs_f64();
                assert!((date(&item.path()) - date(&other)).abs() <= 2.0, "date de {}", other.display());
            }
        }
    }

    #[test]
    fn round_trip_with_filters() {
        let t = Temp::new("aller-retour");
        let extra = t.put(r"Data\a.pdf", b"pdf");
        t.put(r"Data\b.txt", b"non");
        let archive = open(&save(&t, None, |s| s.include = vec![format!(r"{}\*.pdf", extra.parent().unwrap().display())]), None);
        assert!(archive.has_registry && !archive.encrypted);
        assert_eq!(archive.manifest.user, "Léa");
        let out = t.0.join("sortie");
        restore(archive, Mode::Extract(out.clone()), false, false);
        assert!(!out.join(r"Music\chanson.mp3").exists() && !out.join(r"AppData\Local\Temp").exists());
        assert!(out.join("Dossier vide").is_dir());
        fs::remove_file(t.0.join(r"Léa\Music\chanson.mp3")).unwrap();
        fs::remove_dir_all(t.0.join(r"Léa\AppData\Local\Temp")).unwrap();
        same_files(&t.0.join("Léa"), &out);
        let inner = extra.parent().unwrap().to_string_lossy().replace(':', "");
        let aside = out.join("Transferred Documents").join(inner);
        assert_eq!(fs::read(aside.join("a.pdf")).unwrap(), b"pdf");
        assert!(!aside.join("b.txt").exists());
    }

    /// Un profil sauvegardé puis modifié : un fichier changé, un nouveau, un retiré, un verrouillé.
    fn updated(password: Option<&str>, name: &str) -> (Temp, Backup, PathBuf) {
        let t = Temp::new(name);
        let dest = save(&t, password, |_| ());
        let profile = Profile { domain: "PC".into(), user: "Léa".into(), sid: None, path: t.0.join("Léa"), assigned: false, loaded: false, last_used: None };
        t.put(r"Léa\Documents\Lot\1.txt", b"nouvelle version");
        t.put(r"Léa\Documents\nouveau.txt", b"nouveau");
        t.put(r"Léa\Documents\gros.sql", &b"une ligne qui se repete\n".repeat(3_000_000));
        fs::remove_file(t.0.join(r"Léa\Documents\Lot\2.txt")).unwrap();
        let settings = Settings { exclude_types: vec![".mp3".into()], ..Default::default() };
        let b = Backup { profile, settings, excluded: vec![], dest: dest.clone(), password: password.map(Into::into), update: true };
        (t, b, dest)
    }

    #[test]
    fn an_update_only_writes_what_changed() {
        for password in [None, Some("clé")] {
            let (t, b, dest) = updated(password, "maj");
            let before = fs::read(&dest).unwrap();
            let r = backup(&b, &Job::new()).unwrap();
            // Le registre est toujours repris : 1.txt, nouveau.txt, gros.sql et NTUSER.DAT.
            assert_eq!(r.facts[..3].iter().map(|f| f.1.as_str()).collect::<Vec<_>>(), ["4", "1\u{a0}501", "1"]);
            let after = fs::read(&dest).unwrap();
            assert_eq!(before[..before.len() / 2], after[..before.len() / 2], "le début de l'archive n'est pas réécrit");
            let archive = open(&dest, password);
            assert!(archive.verify(&Job::new()).unwrap().is_empty() && archive.manifest.files == archive.files - 1);
            let out = t.0.join("sortie");
            restore(archive, Mode::Extract(out.clone()), false, false);
            fs::remove_file(t.0.join(r"Léa\Music\chanson.mp3")).unwrap();
            fs::remove_dir_all(t.0.join(r"Léa\AppData\Local\Temp")).unwrap();
            same_files(&t.0.join("Léa"), &out);
            assert!(!out.join(r"Documents\Lot\2.txt").exists());
            // Une deuxième mise à jour, sans aucun changement, ne reprend que le registre.
            assert_eq!(backup(&b, &Job::new()).unwrap().facts[0].1, "1");
        }
    }

    #[test]
    fn an_update_keeps_the_old_version_of_a_locked_file() {
        use std::os::windows::fs::OpenOptionsExt;
        let (t, b, dest) = updated(None, "maj-verrou");
        if win::is_admin() {
            return; // le cliché du disque lit ce fichier malgré son verrou
        }
        let _lock = fs::File::options().read(true).share_mode(0).open(t.0.join(r"Léa\Documents\Lot\1.txt")).unwrap();
        backup(&b, &Job::new()).unwrap();
        let out = t.0.join("sortie");
        restore(open(&dest, None), Mode::Extract(out.clone()), false, false);
        assert_eq!(fs::read(out.join(r"Documents\Lot\1.txt")).unwrap(), b"fichier 1");
    }

    #[test]
    fn a_stopped_update_leaves_the_archive_as_it_was() {
        let (_t, b, dest) = updated(Some("clé"), "maj-arret");
        let before = fs::read(&dest).unwrap();
        let job = std::sync::Arc::new(Job::new());
        let other = job.clone();
        let person = std::thread::spawn(move || {
            while !other.state().step.starts_with("Vérification") {
                std::thread::yield_now();
            }
            other.cancel();
        });
        assert!(backup(&b, &job).is_err());
        person.join().unwrap();
        assert!(fs::read(&dest).unwrap() == before);
        assert_eq!(fs::read_dir(dest.parent().unwrap()).unwrap().count(), 2, "aucun journal ne reste");
    }

    #[test]
    fn an_update_cut_by_a_power_failure_is_undone_at_the_next_opening() {
        let (t, b, dest) = updated(None, "maj-coupure");
        let before = fs::read(&dest).unwrap();
        // Le journal est repris pendant la mise à jour, puis remis comme si l'ordinateur s'était éteint juste après.
        let journal = PathBuf::from(format!("{}.annulation", dest.display()));
        let copy = t.0.join("copie");
        let (from, to) = (journal.clone(), copy.clone());
        let watch = std::thread::spawn(move || while fs::copy(&from, &to).is_err() {});
        backup(&b, &Job::new()).unwrap();
        watch.join().unwrap();
        for cut in [0, 1000] {
            let mut half = fs::read(&dest).unwrap();
            half.truncate(half.len() - cut);
            fs::write(&dest, half).unwrap();
            fs::copy(&copy, &journal).unwrap();
            assert_eq!(open(&dest, None).files, 1505);
            assert!(fs::read(&dest).unwrap() == before && !journal.exists());
            backup(&b, &Job::new()).unwrap();
        }
        // Une autre archive a pris la place : ce vieux journal ne doit pas l'abîmer.
        let other = zip_bytes(&t);
        fs::write(&dest, &other).unwrap();
        fs::copy(&copy, &journal).unwrap();
        open(&dest, None);
        assert!(fs::read(&dest).unwrap() == other && !journal.exists());
    }

    fn zip_bytes(t: &Temp) -> Vec<u8> {
        let path = t.0.join("autre.zip");
        zip_of(&path, &[("openwizz.json", br#"{"version":1,"user":"joe"}"#), ("a.txt", &[7; 20_000])]);
        fs::read(path).unwrap()
    }

    #[test]
    fn only_an_archive_of_the_same_profile_is_updated() {
        let (t, mut b, dest) = updated(None, "maj-refus");
        let before = fs::read(&dest).unwrap();
        b.password = Some("clé".into());
        assert!(backup(&b, &Job::new()).is_err(), "une archive ouverte à tous ne devient pas protégée à moitié");
        b.password = None;
        t.put(r"Tom\NTUSER.DAT", b"x");
        b.profile.path = t.0.join("Tom");
        assert!(backup(&b, &Job::new()).is_err());
        assert!(fs::read(&dest).unwrap() == before);
    }

    #[test]
    fn password_protects_the_archive() {
        let t = Temp::new("secret");
        let path = save(&t, Some("sésame"), |_| ());
        assert!(matches!(Archive::open(&path, None), Err(OpenError::NeedPassword)));
        assert!(matches!(Archive::open(&path, Some("faux")), Err(OpenError::WrongPassword)));
        let out = t.0.join("sortie");
        restore(open(&path, Some("sésame")), Mode::Extract(out.clone()), false, false);
        assert_eq!(fs::read(out.join(r"Documents\Lot\42.txt")).unwrap(), b"fichier 42");
        let raw = fs::read(&path).unwrap();
        assert!(!raw.windows(10).any(|w| w == b"fichier 42"));
    }

    #[test]
    fn merge_keeps_newer_files_and_registry() {
        let t = Temp::new("fusion");
        let archive = open(&save(&t, None, |_| ()), None);
        let day = Duration::from_secs(86_400);
        let set = |p: &Path, time| fs::File::options().write(true).open(p).unwrap().set_modified(time).unwrap();
        let old = t.put(r"cible\Documents\Lot\1.txt", b"ancien");
        set(&old, SystemTime::now() - day);
        let recent = t.put(r"cible\Documents\Lot\2.txt", b"plus recent");
        set(&recent, SystemTime::now() + day);
        let hive = t.put(r"cible\NTUSER.DAT", b"registre en service");
        set(&hive, SystemTime::now() - day);
        let cible = t.0.join("cible");

        let r = Restore { archive: archive.clone(), mode: Mode::Merge(cible.clone()), overwrite: false, extras_aside: false, chosen: None };
        let plan = r.simulate().unwrap();
        assert_eq!((plan.replaced, plan.kept), (1, 1));
        assert_eq!(fs::read(&old).unwrap(), b"ancien", "la simulation n'écrit rien");
        restore(archive.clone(), Mode::Merge(cible.clone()), false, false);
        assert_eq!(fs::read(&old).unwrap(), b"fichier 1");
        assert_eq!(fs::read(&recent).unwrap(), b"plus recent");
        assert_eq!(fs::read(&hive).unwrap(), b"registre en service");

        win::set_attributes(&recent, READ_ONLY);
        restore(archive, Mode::Merge(cible), true, false);
        assert_eq!(fs::read(&recent).unwrap(), b"fichier 2");
        assert_eq!(fs::read(&hive).unwrap(), b"registre en service");
    }

    #[test]
    fn locked_file_asks_and_archive_stays_valid() {
        use std::os::windows::fs::OpenOptionsExt;
        let t = Temp::new("verrou");
        let profile = fake_profile(&t);
        let small = t.put(r"Léa\Documents\ouvert.docx", b"x");
        let _a = fs::File::options().read(true).share_mode(0).open(&small).unwrap();
        let _b = fs::File::options().read(true).share_mode(0).open(profile.path.join(r"Pictures\gros.bin")).unwrap();
        let dest = t.0.join("v.trans.zip");
        let b = Backup { profile, settings: Settings::default(), excluded: vec![], dest: dest.clone(), password: None, update: false };
        if win::is_admin() {
            // Le cliché du disque lit ces fichiers malgré leur verrou.
            assert_eq!(backup(&b, &Job::new()).unwrap().warnings, 0);
            let archive = open(&dest, None);
            assert!(archive.manifest.skipped.is_empty() && archive.verify(&Job::new()).unwrap().is_empty());
            return;
        }
        let job = std::sync::Arc::new(Job::new());
        let other = job.clone();
        let person = std::thread::spawn(move || {
            while other.state().question.is_none() {
                std::thread::sleep(Duration::from_millis(5));
            }
            other.answer(crate::job::Answer::AlwaysIgnore);
        });
        let r = backup(&b, &job).unwrap();
        person.join().unwrap();
        assert_eq!(r.warnings, 2, "{}", job.log_text());
        let archive = open(&dest, None);
        assert_eq!(archive.manifest.skipped.len(), 2);
        assert!(archive.verify(&Job::new()).unwrap().is_empty());
    }

    #[test]
    fn hard_drive_mode_copies_the_same_files() {
        let t = Temp::new("disque-dur");
        let profile = fake_profile(&t);
        // Un fichier de chaque sorte : lu par lot, seul, puis en continu.
        t.put(r"Léa\Documents\moyen.bin", &vec![7; 9 << 20]);
        t.put(r"Léa\Documents\enorme.bin", &vec![8; 65 << 20]);
        let hive = t.put("copie.hive", b"registre copie");
        let job = Job::new();
        let inv = scan::inventory(&profile.path, &Settings::default(), &[], &|p: &Path| p.to_path_buf(), &job).unwrap();
        let dest = t.0.join("d.trans.zip");
        let hives = SavedHives(vec![("ntuser.dat", hive.clone())]);
        let options = PackOptions { dest: dest.clone(), password: None, compression: Compression::Fast, volume: None, one_at_a_time: true, hives };
        let packed = archive::pack(&inv, Manifest::default(), None, &options, &job).unwrap();
        packed.writer.commit().unwrap();
        drop(options);
        assert!(!hive.exists(), "la copie du registre est effacée");
        let out = t.0.join("sortie");
        restore(open(&dest, None), Mode::Extract(out.clone()), false, false);
        assert_eq!(fs::read(out.join("NTUSER.DAT")).unwrap(), b"registre copie");
        for e in inv.entries.iter().filter(|e| !e.dir && !e.rel.eq_ignore_ascii_case("NTUSER.DAT")) {
            assert!(fs::read(profile.path.join(&*e.rel)).unwrap() == fs::read(out.join(&*e.rel)).unwrap(), "{}", e.rel);
        }
    }

    #[test]
    fn cancelling_leaves_nothing() {
        let t = Temp::new("annule");
        let b = Backup { profile: fake_profile(&t), settings: Settings::default(), excluded: vec![], dest: t.0.join("c.trans.zip"), password: None, update: false };
        let job = Job::new();
        job.cancel();
        assert!(backup(&b, &job).is_err());
        assert_eq!(fs::read_dir(&t.0).unwrap().count(), 1);
    }

    #[test]
    fn damage_is_detected() {
        let t = Temp::new("abime");
        let path = save(&t, None, |s| s.compression = Compression::None);
        let mut raw = fs::read(&path).unwrap();
        let at = raw.windows(10).position(|w| w == b"fichier 42").unwrap();
        raw[at] ^= 1;
        fs::write(&path, raw).unwrap();
        assert_eq!(open(&path, None).verify(&Job::new()).unwrap().len(), 1);
    }

    fn zip_of(path: &Path, files: &[(&str, &[u8])]) {
        let mut z = zip::ZipWriter::new(fs::File::create(path).unwrap());
        for (name, data) in files {
            z.start_file(*name, zip::write::SimpleFileOptions::default()).unwrap();
            z.write_all(data).unwrap();
        }
        z.finish().unwrap();
    }

    #[test]
    fn reads_an_archive_of_the_original() {
        let t = Temp::new("ancienne");
        let path = t.0.join("vieux.trans.zip");
        let xml = "<Transfer><OS>6.1</OS><DomainName>BUREAU</DomainName><Username>joe</Username><UserSid>S-1-5-21-1-2-3-1001</UserSid><Path>C:\\Users\\joe</Path></Transfer>";
        zip_of(&path, &[
            ("transfer.transfer.xml", xml.as_bytes()),
            ("Documents\\lettre.txt", b"bonjour"),
            ("81C5A8FA-085A-43c7-B2D5-0B20CDA20279", b"registre"),
            ("822868F4-B303-4c0a-A281-58A05E64FD38/ExportedRegistryKeys.dat", b"interne"),
            ("ee26c452-2646-43c7-a12c-22f3bf3f2f2e", b"image"),
        ]);
        let archive = open(&path, None);
        assert!(archive.manifest.legacy && archive.has_registry);
        assert_eq!((archive.manifest.domain.as_str(), archive.manifest.user.as_str()), ("BUREAU", "joe"));
        let out = t.0.join("sortie");
        let r = restore(archive, Mode::Extract(out.clone()), false, false);
        assert_eq!(r.facts[0].1, "3");
        assert_eq!(fs::read(out.join(r"Documents\lettre.txt")).unwrap(), b"bonjour");
        assert_eq!(fs::read(out.join("NTUSER.DAT")).unwrap(), b"registre");
    }

    #[test]
    fn very_large_files_survive() {
        let t = Temp::new("tres-gros");
        let mut seed = 7u64;
        let noise: Vec<u8> = (0..66 << 17)
            .flat_map(|_| {
                seed ^= seed << 13;
                seed ^= seed >> 7;
                seed ^= seed << 17;
                seed.to_le_bytes()
            })
            .collect();
        t.put(r"P\NTUSER.DAT", b"x");
        t.put(r"P\hasard.pak", &noise);
        t.put(r"P\texte.sql", &b"une ligne qui se repete\n".repeat(3_000_000));
        let profile = Profile { domain: "".into(), user: "P".into(), sid: None, path: t.0.join("P"), assigned: false, loaded: false, last_used: None };
        let dest = t.0.join("p.trans.zip");
        let b = Backup { profile, settings: Settings::default(), excluded: vec![], dest: dest.clone(), password: Some("clé".into()), update: false };
        backup(&b, &Job::new()).unwrap();
        let archive = open(&dest, Some("clé"));
        assert!(archive.archive_bytes < noise.len() as u64 + (4 << 20), "le texte est compressé");
        restore(archive, Mode::Extract(t.0.join("s")), false, false);
        same_files(&t.0.join("P"), &t.0.join("s"));
    }

    #[test]
    fn archives_made_before_the_new_name_still_open() {
        let t = Temp::new("avant");
        let path = t.0.join("avant.trans.zip");
        zip_of(&path, &[("Documents/a.txt", b"a"), ("profil-express.json", br#"{"version":1,"user":"joe"}"#)]);
        let archive = open(&path, None);
        assert_eq!((archive.manifest.user.as_str(), archive.manifest.legacy), ("joe", false));
        restore(archive, Mode::Extract(t.0.join("s")), false, false);
        assert_eq!(fs::read_dir(t.0.join("s")).unwrap().count(), 1, "le manifeste n'est pas extrait");
    }

    #[test]
    fn odd_folders_and_junctions_are_not_followed() {
        let t = Temp::new("points");
        let p = fake_profile(&t);
        fs::create_dir(format!(r"\\?\{}\Documents\...", p.path.display())).unwrap();
        let link = p.path.join("Jonction");
        junction(&link, &p.path.join("Documents"));
        let inv = scan::inventory(&p.path, &Settings::default(), &[], &|p: &Path| p.to_path_buf(), &Job::new()).unwrap();
        assert_eq!(inv.unreadable.len(), 1);
        assert_eq!(inv.entries.iter().filter(|e| !e.dir).count(), 1505);
    }

    fn junction(link: &Path, to: &Path) {
        let made = std::process::Command::new("cmd").args(["/c", "mklink", "/J"]).arg(link).arg(to).output().unwrap();
        assert!(made.status.success());
    }

    #[test]
    fn links_never_lead_outside_the_profile() {
        let t = Temp::new("lien");
        t.put(r"cible\NTUSER.DAT", b"x");
        t.put(r"cible\Images\b.txt", b"x");
        let outside = t.0.join("dehors");
        fs::create_dir(&outside).unwrap();
        junction(&t.0.join(r"cible\Documents"), &outside);
        // Comme « Ma musique » de Windows : un lien vers un autre dossier du même profil reste suivi.
        junction(&t.0.join(r"cible\Photos"), &t.0.join(r"cible\Images"));
        let path = t.0.join("l.zip");
        zip_of(&path, &[("openwizz.json", br#"{"version":1,"user":"joe"}"#), ("Documents/x.dll", b"x"), ("Documents/Sous/", b""), ("documents/Sous/y.dll", b"y"), ("Photos/c.txt", b"c")]);
        let job = Job::new();
        let r = Restore { archive: open(&path, None), mode: Mode::Merge(t.0.join("cible")), overwrite: true, extras_aside: false, chosen: None }.run(&job).unwrap();
        assert_eq!(r.warnings, 1, "{}", job.log_text());
        assert_eq!(fs::read_dir(&outside).unwrap().count(), 0);
        let aside = t.0.join(r"cible\Transferred Documents\Documents");
        assert_eq!((fs::read(aside.join("x.dll")).unwrap(), fs::read(aside.join(r"Sous\y.dll")).unwrap()), (b"x".to_vec(), b"y".to_vec()));
        assert_eq!(fs::read(t.0.join(r"cible\Images\c.txt")).unwrap(), b"c");
    }

    #[test]
    fn a_link_made_during_the_copy_is_refused() {
        let t = Temp::new("lien-tardif");
        t.put(r"cible\NTUSER.DAT", b"x");
        let (outside, folder) = (t.0.join("dehors"), t.0.join(r"cible\Documents"));
        fs::create_dir(&outside).unwrap();
        fs::create_dir(&folder).unwrap();
        let path = t.0.join("l.zip");
        zip_of(&path, &[("openwizz.json", br#"{"version":1,"user":"joe"}"#), ("Documents/x.dll", b"x")]);
        let r = Restore { archive: open(&path, None), mode: Mode::Merge(t.0.join("cible")), overwrite: true, extras_aside: false, chosen: None };
        let plan = r.simulate().unwrap();
        fs::remove_dir(&folder).unwrap();
        junction(&folder, &outside);
        assert_eq!(archive::extract(&r.archive, &plan, &Job::new()).unwrap(), 1);
        assert_eq!(fs::read_dir(&outside).unwrap().count(), 0);
    }

    #[test]
    fn dangerous_names_are_refused() {
        let t = Temp::new("danger");
        for (i, name) in ["../dehors.txt", "a/../../b", "C:/Windows/x", "__dossiers__/C/../x", "a:flux", ".. /x", "a/.. /x"].iter().enumerate() {
            let path = t.0.join(format!("{i}.zip"));
            zip_of(&path, &[("transfer.transfer.xml", b"<A></A>"), (name, b"x")]);
            assert!(matches!(Archive::open(&path, None), Err(OpenError::Other(_))), "{name}");
        }
    }

    #[test]
    fn split_archive_reads_back_and_misses_nothing_silently() {
        let t = Temp::new("morceaux");
        let p = fake_profile(&t);
        let job = Job::new();
        let inv = scan::inventory(&p.path, &Settings::default(), &[], &|p: &Path| p.to_path_buf(), &job).unwrap();
        let options = PackOptions { dest: t.0.join("m.trans.zip"), password: None, compression: Compression::None, volume: Some(3_000_000), one_at_a_time: false, hives: SavedHives::default() };
        let packed = archive::pack(&inv, Manifest::default(), None, &options, &job).unwrap();
        assert!(open(&packed.writer.part_base(), None).verify(&Job::new()).unwrap().is_empty());
        let files = packed.writer.commit().unwrap();
        assert_eq!(files.len(), 5);
        assert!(open(&files[0], None).verify(&Job::new()).unwrap().is_empty());
        fs::remove_file(&files[4]).unwrap();
        assert!(matches!(Archive::open(&files[0], None), Err(OpenError::Other(_))));
    }

    #[test]
    fn stopping_during_the_check_keeps_the_previous_archive() {
        let t = Temp::new("precedente");
        let dest = t.put("p.trans.zip", b"archive precedente");
        // Le mot de passe ralentit la relecture : l'arrêt arrive toujours pendant celle-ci.
        let b = Backup { profile: fake_profile(&t), settings: Settings::default(), excluded: vec![], dest: dest.clone(), password: Some("clé".into()), update: false };
        let job = std::sync::Arc::new(Job::new());
        let other = job.clone();
        let person = std::thread::spawn(move || {
            while !other.state().step.starts_with("Vérification") {
                std::thread::yield_now();
            }
            other.cancel();
        });
        assert!(backup(&b, &job).is_err());
        person.join().unwrap();
        assert_eq!(fs::read(&dest).unwrap(), b"archive precedente");
        assert_eq!(fs::read_dir(&t.0).unwrap().count(), 2, "aucun fichier .part ne reste");
    }

    #[test]
    fn new_profile_never_overwrites_extra_folders() {
        let t = Temp::new("dossier-en-plus");
        let extra = t.put(r"Data\a.txt", b"ancien");
        let dest = save(&t, None, |s| s.include = vec![extra.parent().unwrap().display().to_string()]);
        let archive = open(&dest, None);
        assert_eq!(archive.extra_folders, [extra.parent().unwrap()]);
        let mode = Mode::NewProfile(Account { user: "ow-essai".into(), ..Default::default() });
        let plan = Restore { archive, mode, overwrite: true, extras_aside: false, chosen: None }.simulate().unwrap();
        assert_eq!(plan.replaced, 0);
        assert!(plan.steps.iter().any(|s| s.dest.ends_with(r"Data\a.txt") && s.dest != extra), "rangé à part");
    }

    #[test]
    fn extra_folders_never_reach_windows() {
        let t = Temp::new("systeme");
        let path = t.0.join("s.zip");
        let drive = std::env::var("SystemDrive").unwrap().replace(':', "");
        let bad = ["Windows/System32/x.dll", "wInDoWs/x.exe", "Program Files/x/x.exe", "ProgramData/x.txt", "Users/All Users/x.txt"];
        let mut names: Vec<String> = bad.iter().map(|b| format!("__dossiers__/{drive}/{b}")).collect();
        names.push("__dossiers__/UNC/localhost/C$/x.txt".into());
        let good = format!("__dossiers__/{drive}/ow-essai/Windows/x.txt");
        let mut files: Vec<(&str, &[u8])> = vec![("openwizz.json", br#"{"version":1,"user":"joe"}"#), (&good, b"x")];
        files.extend(names.iter().map(|n| (n.as_str(), b"x".as_slice())));
        zip_of(&path, &files);
        let plan = Restore { archive: open(&path, None), mode: Mode::Merge(t.0.clone()), overwrite: true, extras_aside: false, chosen: None }.simulate().unwrap();
        let (inside, outside): (Vec<_>, Vec<_>) = plan.steps.iter().map(|s| &s.dest).partition(|d| d.starts_with(&t.0));
        assert_eq!((inside.len(), outside.len()), (names.len(), 1), "{outside:?}");
    }

    #[test]
    fn longest_names_survive() {
        let t = Temp::new("nom-long");
        let name = format!("{}.txt", "a".repeat(251));
        let profile = fake_profile(&t);
        t.put(&format!(r"Léa\{name}"), b"x");
        let dest = t.0.join("l.trans.zip");
        backup(&Backup { profile, settings: Settings::default(), excluded: vec![], dest: dest.clone(), password: None, update: false }, &Job::new()).unwrap();
        restore(open(&dest, None), Mode::Extract(t.0.join("s")), false, false);
        assert_eq!(fs::read(t.0.join("s").join(name)).unwrap(), b"x");
    }

    #[test]
    fn wallpaper_never_replaces_a_picture() {
        let t = Temp::new("fond");
        t.put(r"P\NTUSER.DAT", b"x");
        t.put(r"P\Pictures\fond.jpg", b"photo du profil");
        let image = t.put("fond.jpg", b"fond");
        let job = Job::new();
        let inv = scan::inventory(&t.0.join("P"), &Settings::default(), &[], &|p: &Path| p.to_path_buf(), &job).unwrap();
        let options = PackOptions { dest: t.0.join("w.trans.zip"), password: None, compression: Compression::None, volume: None, one_at_a_time: false, hives: SavedHives::default() };
        let files = archive::pack(&inv, Manifest::default(), Some(&image), &options, &job).unwrap().writer.commit().unwrap();
        let out = t.0.join("s");
        restore(open(&files[0], None), Mode::Extract(out.clone()), false, false);
        assert_eq!(fs::read(out.join(r"Pictures\fond.jpg")).unwrap(), b"photo du profil");
        let placed = archive::wallpaper_path(&out, "fond.jpg");
        assert_eq!(fs::read(&placed).unwrap(), b"fond");
        fs::write(&placed, "autre image").unwrap();
        restore(open(&files[0], None), Mode::Extract(out), true, false);
        assert_eq!(fs::read(&placed).unwrap(), b"autre image");
    }

    #[test]
    fn signed_in_profiles_are_never_deleted() {
        let profile = |sid: &str, path: &str, loaded| KnownProfile { sid: sid.into(), path: path.into(), loaded };
        let known = [
            profile("moi", r"C:\Users\Joe", true),
            profile("moi-domaine", r"c:\users\joe\", false),
            profile("parent", r"C:\Users", false),
            profile("autre", r"C:\Users\Joey", false),
        ];
        for refused in ["moi", "moi-domaine", "parent", "inconnu"] {
            assert!(deletable(refused, &known).is_err(), "{refused}");
        }
        assert_eq!(deletable("autre", &known).unwrap(), Path::new(r"C:\Users\Joey"));
        assert_eq!(win::delete_account("DOMAINE", "joe", "S-1-5-21-1-2-3-1001"), Ok(false), "un compte de domaine reste");
        // Sur cet ordinateur aussi : la personne qui lance l'essai est connectée.
        let real = win::known_profiles();
        let open: Vec<_> = real.iter().filter(|k| k.loaded).collect();
        assert!(!open.is_empty() && open.iter().all(|k| deletable(&k.sid, &real).is_err()));
    }

    #[test]
    fn a_real_profile_is_deleted() {
        // Crée un compte Windows : seulement sur les ordinateurs jetables de GitHub.
        // Windows Server refuse un mot de passe qui contient le nom du compte.
        if std::env::var_os("GITHUB_ACTIONS").is_none() || !win::is_admin() {
            return;
        }
        let (user, mut buffer) = ("ow-essai", [0u16; 260]);
        win::create_account(user, &NewAccount { password: "Mot2Passe!Jetable".into(), ..Default::default() }).unwrap();
        let sid = win::sid_of(&win::computer_name(), user).unwrap();
        unsafe { windows::Win32::UI::Shell::CreateProfile(&windows::core::HSTRING::from(&sid), &windows::core::HSTRING::from(user), &mut buffer) }.unwrap();
        let folder = win::profile_path(&sid).unwrap();
        fs::write(folder.join("note.txt"), b"x").unwrap();
        assert_eq!(delete_profile(&sid, &Job::new()).unwrap().warnings, 0);
        assert!(!folder.exists() && win::profile_path(&sid).is_none());
        assert!(win::sid_of(&win::computer_name(), user).is_none(), "le compte est supprimé aussi");
    }

    #[test]
    fn names_are_checked() {
        assert!(valid_user("Léa Martin").is_ok());
        for bad in ["", "..", "a/b", r"a\b", "x.", " x", "a:b"] {
            assert!(valid_user(bad).is_err(), "{bad}");
        }
        assert!(valid_computer("PC-SALON").is_ok());
        assert!(valid_computer("12345").is_err() && valid_computer("PC SALON").is_err());
    }

    #[test]
    fn folder_names_follow_windows() {
        let t = Temp::new("noms");
        assert_eq!(new_folder(&t.0, "corp.example.com", "joe").unwrap(), t.0.join("joe"));
        fs::create_dir(t.0.join("joe")).unwrap();
        assert_eq!(new_folder(&t.0, "corp.example.com", "joe").unwrap(), t.0.join("joe.CORP"));
        fs::create_dir(t.0.join("joe.CORP")).unwrap();
        assert_eq!(new_folder(&t.0, "corp.example.com", "joe").unwrap(), t.0.join("joe.CORP.000"));
    }
}
