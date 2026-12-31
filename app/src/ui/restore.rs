//! Écran « Restaurer » : archive, destination, compte et simulation.

use super::*;
use crate::archive::{Action, Plan};
use crate::tasks::{Account, valid_computer, valid_user};
use crate::win::NewAccount;

#[derive(Clone, Copy, PartialEq, Default)]
enum Kind {
    #[default]
    New,
    Merge,
    Extract,
}

/// Résultat d'une simulation, prêt à afficher.
pub struct Preview {
    plan: Plan,
    replaced: Vec<String>,
}

#[derive(Default)]
pub struct State {
    pub plan: Option<Result<Preview, String>>,
    pending: Option<Receiver<Result<Preview, String>>>,
    kind: Kind,
    merge_into: Option<PathBuf>,
    extract_to: Option<PathBuf>,
    account: Account,
    new: NewAccount,
    confirm: String,
    /// Dernier nom local vérifié, et s'il existe.
    checked: Option<(String, bool)>,
    rename: bool,
    computer: String,
    join: bool,
    join_user: String,
    join_password: String,
    browsers: Vec<&'static str>,
}

impl State {
    pub fn poll(&mut self) -> bool {
        if let Some(result) = self.pending.as_ref().and_then(|rx| rx.try_recv().ok()) {
            self.pending = None;
            self.plan = Some(result);
        }
        self.pending.is_some()
    }

    /// Valeurs de départ tirées de l'archive.
    pub fn prepare(&mut self, archive: &Archive, admin: bool) {
        let m = &archive.manifest;
        *self = Self {
            kind: if admin && archive.has_registry { Kind::New } else { Kind::Merge },
            account: Account { domain: m.new_domain(), user: m.user.clone(), ..Default::default() },
            computer: m.computer.clone(),
            browsers: archive.browsers(),
            ..Default::default()
        };
    }

    /// Propose le profil de la session ouverte tant que rien n'est choisi.
    pub fn suggest(&mut self, profiles: &[Profile], admin: bool) {
        if self.merge_into.is_none() {
            self.merge_into = profiles.iter().find(|p| p.loaded && (admin || !p.other_account())).map(|p| p.path.clone());
        }
    }

    #[cfg(test)]
    pub fn set_destination(&mut self, path: PathBuf) {
        self.extract_to = Some(path);
    }

    fn exists(&mut self) -> bool {
        let user = &self.account.user;
        match &self.checked {
            Some((name, exists)) if name == user => *exists,
            _ => {
                let exists = win::sid_of(&win::computer_name(), user).is_some();
                self.checked = Some((user.clone(), exists));
                exists
            }
        }
    }

    fn mode(&mut self) -> Result<Mode, String> {
        match self.kind {
            Kind::Merge => self.merge_into.clone().map(Mode::Merge).ok_or_else(|| tr!("Choisis le profil à compléter.", "Choose the profile to add files to.").into()),
            Kind::Extract => self.extract_to.clone().map(Mode::Extract).ok_or_else(|| tr!("Choisis le dossier de destination.", "Choose the destination folder.").into()),
            Kind::New => {
                valid_user(&self.account.user)?;
                let local = win::is_local(&self.account.domain);
                let create = local && !self.exists();
                if create {
                    if self.account.user.chars().count() > 20 {
                        return Err(tr!("Le nom d'un nouveau compte est limité à 20 caractères.", "A new account name can have up to 20 characters.").into());
                    }
                    if self.new.password != self.confirm {
                        return Err(tr!("Les deux mots de passe du compte sont différents.", "The two account passwords don't match.").into());
                    }
                }
                if self.rename {
                    valid_computer(&self.computer)?;
                }
                if self.join && !local && self.join_user.is_empty() {
                    return Err(tr!("Indique qui peut ajouter l'ordinateur au domaine.", "Enter an account that can join the computer to the domain.").into());
                }
                Ok(Mode::NewProfile(Account {
                    create: create.then(|| self.new.clone()),
                    rename: self.rename.then(|| self.computer.clone()),
                    join: (self.join && !local).then(|| (self.join_user.clone(), self.join_password.clone())),
                    ..self.account.clone()
                }))
            }
        }
    }
}

impl App {
    pub fn restore_page(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        let ready = self.opened.archive.is_some();
        if ready {
            self.restore_footer(ui);
        }
        page(ui, |ui| {
            title(ui, tr!("Restaurer un profil", "Restore a profile"), if ready { "" } else { tr!("Ouvre une archive créée ici, ou avec l'ancienne application.", "Open an archive made with this app or the previous one.") });
            ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                self.archive_card(ui, frame);
                if self.opened.archive.is_some() {
                    if !self.restore.browsers.is_empty() {
                        muted(ui, browser_warning(&self.restore.browsers));
                    }
                    self.destination(ui, frame);
                    self.preview(ui);
                }
            });
        });
    }

    /// Ouverture de l'archive : zone de dépôt, mot de passe, puis résumé.
    pub fn archive_card(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        if let Some(a) = &self.opened.archive {
            let m = &a.manifest;
            let mut change = false;
            card(ui, |ui| {
                ui.horizontal(|ui| {
                    section(ui, &if m.domain.is_empty() { m.user.clone() } else { format!("{}\\{}", m.domain, m.user) });
                    if a.encrypted {
                        badge(ui, tr!("Protégée", "Protected"));
                    }
                    if m.legacy {
                        badge(ui, tr!("Ancienne application", "Previous app"));
                    }
                    ui.with_layout(Layout::right_to_left(Align::Center), |ui| change = ui.button(tr!("Changer d'archive…", "Change archive…")).clicked());
                });
                ui.add(Label::new(RichText::new(a.path.display().to_string()).small().color(palette(ui).muted)).truncate());
                ui.add_space(4.0);
                ui.columns(4, |c| {
                    let made = if m.created > 0 { format::date(format::from_unix(m.created)) } else { tr!("Date inconnue", "Unknown date").into() };
                    for (ui, (name, value)) in c.iter_mut().zip([
                        (tr!("Créée le", "Created"), made),
                        (tr!("Ordinateur", "Computer"), if m.computer.is_empty() { m.os.clone() } else { m.computer.clone() }),
                        (tr!("Contenu", "Contents"), format!("{}, {}", format::count(a.files, tr!("fichier", "file")), format::size(a.bytes))),
                        ("Archive", format::size(a.archive_bytes)),
                    ]) {
                        ui.spacing_mut().item_spacing.y = 2.0;
                        muted(ui, name);
                        ui.add(Label::new(strong(value)).truncate()).on_hover_text(&m.os);
                    }
                });
            });
            if change {
                self.choose_archive(frame);
            }
            return;
        }
        card(ui, |ui| {
            if self.opened.pending.is_some() {
                ui.horizontal(|ui| {
                    ui.spinner();
                    ui.label(tr!("Ouverture de l'archive…", "Opening the archive…"));
                });
                return;
            }
            if self.opened.asks_password {
                section(ui, tr!("Cette archive est protégée", "This archive is protected"));
                let r = field(ui, tr!("Mot de passe", "Password"), &mut self.opened.password, true);
                let enter = r.lost_focus() && ui.input(|i| i.key_pressed(Key::Enter));
                if let Some(e) = &self.opened.error {
                    notice(ui, e);
                }
                ui.horizontal(|ui| {
                    let go = primary(ui, !self.opened.password.is_empty(), tr!("Ouvrir", "Open")).clicked();
                    if (go || enter)
                        && !self.opened.password.is_empty()
                        && let Some(path) = self.opened.path.clone()
                    {
                        self.open_archive(path);
                    }
                    if ui.button(tr!("Changer d'archive…", "Change archive…")).clicked() {
                        self.choose_archive(frame);
                    }
                });
                return;
            }
            if let Some(e) = &self.opened.error {
                notice(ui, e);
            }
            ui.vertical_centered(|ui| {
                ui.add_space(34.0);
                let (spot, _) = ui.allocate_exact_size(vec2(64.0, 64.0), Sense::hover());
                tile(ui, spot.center(), 64.0, 18.0, palette(ui).data, icon('\u{E8E5}', 28.0));
                ui.add_space(4.0);
                // Windows bloque le glisser-déposer vers une fenêtre d'administrateur.
                section(ui, if self.admin { tr!("Choisis une archive", "Choose an archive") } else { tr!("Dépose une archive ici", "Drop an archive here") });
                muted(ui, tr!("Un fichier .trans.zip, ou le premier morceau .001", "A .trans.zip file, or the first part (.001)"));
                ui.add_space(6.0);
                if primary(ui, true, tr!("Choisir une archive…", "Choose an archive…")).clicked() {
                    self.choose_archive(frame);
                }
                ui.add_space(34.0);
            });
        });
    }

    fn destination(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        let registry = self.opened.archive.as_ref().is_some_and(|a| a.has_registry);
        let before = self.restore.kind;
        ui.add_space(4.0);
        section(ui, tr!("Que faire de ce profil ?", "What do you want to do with this profile?"));
        let height = if ui.available_width() < 800.0 { 122.0 } else { 104.0 };
        let new_refused = match () {
            _ if !registry => tr!("Cette archive ne contient pas les réglages Windows du profil : elle ne peut pas créer un profil complet.", "This archive doesn't contain the profile's Windows settings, so it can't create a full profile."),
            _ if !self.admin => tr!("Créer un profil Windows nécessite les droits administrateur.", "Creating a Windows profile requires administrator rights."),
            _ => "",
        };
        ui.columns(3, |c| {
            for (ui, (kind, code, name, text, refused)) in c.iter_mut().zip([
                (Kind::New, '\u{E8FA}', tr!("Créer le profil Windows", "Create Windows profile"), tr!("Le compte retrouve ses fichiers, son bureau et ses réglages.", "The account gets its files, desktop and settings back."), new_refused),
                (Kind::Merge, '\u{E8C8}', tr!("Compléter un profil", "Add to a profile"), tr!("Ajoute les fichiers à un profil déjà utilisé, sans toucher à ses réglages.", "Adds the files to a profile already in use, without changing its settings."), ""),
                (Kind::Extract, '\u{E8DE}', tr!("Extraire dans un dossier", "Extract to a folder"), tr!("Copie simplement les fichiers où tu veux.", "Simply copies the files wherever you want."), ""),
            ]) {
                if choice(ui, self.restore.kind == kind, refused, code, name, text, height).clicked() {
                    self.restore.kind = kind;
                }
            }
        });
        if self.restore.kind != before {
            self.restore.plan = None;
        }
        if !registry {
            muted(ui, new_refused);
        } else if !new_refused.is_empty() && locked(ui, new_refused) {
            self.elevate(ui.ctx());
        }
        card(ui, |ui| {
            match self.restore.kind {
                Kind::New => self.account_form(ui),
                Kind::Merge => self.merge_form(ui, frame),
                Kind::Extract => {
                    let shown = self.restore.extract_to.as_ref().map_or(tr!("Aucun dossier choisi", "No folder chosen").into(), |p| p.display().to_string());
                    ui.horizontal(|ui| {
                        if ui.button(tr!("Choisir le dossier…", "Choose folder…")).clicked()
                            && let Some(path) = rfd::FileDialog::new().set_parent(frame).pick_folder()
                        {
                            self.restore.extract_to = Some(path);
                            self.restore.plan = None;
                        }
                        ui.add(Label::new(shown).truncate());
                    });
                }
            }
            ui.separator();
            let mut changed = false;
            if self.restore.kind != Kind::New {
                changed |= ui.checkbox(&mut self.settings.overwrite, tr!("Toujours remplacer les fichiers existants", "Always replace existing files")).changed();
                if !self.settings.overwrite {
                    muted(ui, tr!("Sinon, le fichier le plus récent est gardé.", "Otherwise, the newer file is kept."));
                }
            }
            let extras = self.opened.archive.as_ref().is_some_and(|a| a.has_extras);
            if extras && self.restore.kind != Kind::Extract {
                let text = tr!("Ranger les dossiers en plus dans « Transferred Documents », pas à leur place d'origine", "Put extra folders in “Transferred Documents” instead of their original location");
                changed |= ui.checkbox(&mut self.settings.no_restore, text).changed();
                let folders = self.opened.archive.as_ref().map_or(&[][..], |a| &a.extra_folders);
                if !self.settings.no_restore && !folders.is_empty() {
                    muted(ui, tr!("Ces dossiers seront écrits hors du profil. Ceux de Windows et des programmes seront rangés à part :", "These folders will be written outside the profile. Those belonging to Windows and programs will be stored separately:"));
                    ScrollArea::vertical().id_salt("en-plus").max_height(80.0).auto_shrink([false, true]).show(ui, |ui| {
                        folders.iter().for_each(|f| _ = muted(ui, f.display().to_string()));
                    });
                }
            }
            if changed {
                self.restore.plan = None;
                self.save_settings();
            }
        });
    }

    fn merge_form(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        let before = self.restore.merge_into.clone();
        ui.horizontal(|ui| {
            ui.label(tr!("Profil à compléter", "Profile to add files to"));
            let shown = before.as_ref().map_or(tr!("Choisir…", "Choose…").into(), |p| p.display().to_string());
            ComboBox::from_id_salt("fusion").width(300.0).selected_text(shown).show_ui(ui, |ui| {
                for p in self.profiles.iter().filter(|p| p.assigned) {
                    let name = format!("{}   {}", p.user, p.path.display());
                    if self.admin || !p.other_account() {
                        ui.selectable_value(&mut self.restore.merge_into, Some(p.path.clone()), name);
                    } else {
                        lockable(ui, &name, needs_admin());
                    }
                }
            });
            if ui.button(tr!("Autre dossier…", "Other folder…")).clicked()
                && let Some(path) = rfd::FileDialog::new().set_parent(frame).pick_folder()
            {
                match Profile::from_folder(&path) {
                    Ok(p) => self.restore.merge_into = Some(p.path),
                    Err(e) => self.folder_refused(&path, e),
                }
            }
        });
        if !self.admin
            && self.profiles.iter().any(Profile::other_account)
            && locked(ui, tr!("Compléter le profil d'un autre compte nécessite les droits administrateur.", "Adding files to another account's profile requires administrator rights."))
        {
            self.elevate(ui.ctx());
        }
        if self.restore.merge_into != before {
            self.restore.plan = None;
        }
        let open = self.profiles.iter().any(|p| p.loaded && Some(&p.path) == self.restore.merge_into.as_ref());
        if open {
            muted(ui, tr!("Ferme tes programmes avant de commencer : un fichier ouvert ne peut pas être remplacé.", "Close your programs before you start: an open file can't be replaced."));
        }
    }

    fn account_form(&mut self, ui: &mut Ui) {
        let s = &mut self.restore;
        section(ui, tr!("Compte de destination", "Destination account"));
        field(ui, tr!("Nom d'utilisateur", "User name"), &mut s.account.user, false);
        let r = field(ui, tr!("Domaine", "Domain"), &mut s.account.domain, false);
        r.on_hover_text(tr!("Vide pour un compte de cet ordinateur", "Leave empty for an account on this computer"));
        let local = win::is_local(&s.account.domain);
        if local && valid_user(&s.account.user).is_ok() {
            if s.exists() {
                muted(ui, tr!("Ce compte existe sur cet ordinateur. Son profil sera remplacé par celui de l'archive ; l'ancien dossier reste sur le disque.", "This account exists on this computer. Its profile will be replaced by the one in the archive; the old folder stays on the drive."));
            } else {
                ui.add_space(4.0);
                section(ui, tr!("Nouveau compte sur cet ordinateur", "New account on this computer"));
                field(ui, tr!("Nom complet", "Full name"), &mut s.new.full_name, false);
                field(ui, "Description", &mut s.new.description, false);
                field(ui, tr!("Mot de passe", "Password"), &mut s.new.password, true);
                field(ui, tr!("Encore une fois", "Confirm password"), &mut s.confirm, true);
                ui.horizontal(|ui| {
                    ui.radio_value(&mut s.new.admin, false, tr!("Utilisateur standard", "Standard user"));
                    ui.radio_value(&mut s.new.admin, true, tr!("Administrateur", "Administrator"));
                });
                // Windows refuse d'exiger un changement de mot de passe et de l'interdire à la fois.
                let free = !s.new.cannot_change && !s.new.never_expires;
                ui.add_enabled(free, Checkbox::new(&mut s.new.must_change, tr!("Doit changer de mot de passe à la première ouverture", "Must change password at first sign-in")));
                ui.add_enabled(!s.new.must_change, Checkbox::new(&mut s.new.cannot_change, tr!("Ne peut pas changer de mot de passe", "Can't change password")));
                ui.add_enabled(!s.new.must_change, Checkbox::new(&mut s.new.never_expires, tr!("Le mot de passe n'expire jamais", "Password never expires")));
                ui.checkbox(&mut s.new.disabled, tr!("Compte désactivé", "Account disabled"));
            }
        }
        if !local {
            ui.checkbox(&mut s.join, tr!("Ajouter d'abord cet ordinateur au domaine", "Join this computer to the domain first"));
            if s.join {
                field(ui, tr!("Compte autorisé", "Authorized account"), &mut s.join_user, false);
                field(ui, tr!("Son mot de passe", "Its password"), &mut s.join_password, true);
            }
        }
        ui.checkbox(&mut s.account.default_logon, tr!("Proposer ce compte à l'ouverture de session", "Suggest this account at sign-in"));
        ui.checkbox(&mut s.rename, tr!("Renommer cet ordinateur", "Rename this computer"));
        if s.rename {
            field(ui, tr!("Nouveau nom", "New name"), &mut s.computer, false);
        }
    }

    fn preview(&mut self, ui: &mut Ui) {
        if self.restore.pending.is_some() {
            ui.horizontal(|ui| {
                ui.spinner();
                ui.label(tr!("Comparaison avec le disque…", "Comparing with the drive…"));
            });
        }
        match &self.restore.plan {
            Some(Err(e)) => notice(ui, e),
            Some(Ok(p)) => card(ui, |ui| {
                section(ui, tr!("Simulation : rien n'a été écrit", "Preview: nothing has been written"));
                ui.columns(4, |c| {
                    for (ui, (name, value)) in c.iter_mut().zip([
                        (tr!("Nouveaux", "New"), format::number(p.plan.new)),
                        (tr!("Remplacés", "Replaced"), format::number(p.plan.replaced)),
                        (tr!("Gardés tels quels", "Left as they are"), format::number(p.plan.kept)),
                        (tr!("À écrire", "To write"), format::size(p.plan.bytes)),
                    ]) {
                        muted(ui, name);
                        ui.label(strong(value).size(18.0));
                    }
                });
                if !p.replaced.is_empty() {
                    ui.add_space(4.0);
                    muted(ui, tr!("Fichiers qui seraient remplacés :", "Files that would be replaced:"));
                    let rows = ScrollArea::vertical().id_salt("remplaces").max_height(140.0).auto_shrink([false, true]);
                    rows.show_rows(ui, 16.0, p.replaced.len(), |ui, range| {
                        for path in &p.replaced[range] {
                            ui.add(Label::new(RichText::new(path).small()).truncate());
                        }
                    });
                }
            }),
            None => {}
        }
    }

    fn restore_job(&mut self) -> Result<Restore, String> {
        let archive = self.opened.archive.clone().ok_or(tr!("Aucune archive ouverte.", "No archive is open."))?;
        let mode = self.restore.mode()?;
        Ok(Restore { archive, mode, overwrite: self.settings.overwrite, extras_aside: self.settings.no_restore, chosen: None })
    }

    fn restore_footer(&mut self, ui: &mut Ui) {
        footer(ui, |ui| {
            let simulate = ui.add_enabled(self.restore.pending.is_none(), Button::new(tr!("Simuler", "Preview"))).on_hover_text(tr!("Montre ce qui changerait, sans rien écrire", "Shows what would change, without writing anything"));
            if simulate.clicked() {
                match self.restore_job() {
                    Ok(r) => {
                        self.restore.plan = None;
                        self.restore.pending = Some(background(move || {
                            let plan = r.simulate()?;
                            let replaced = plan.steps.iter().filter(|s| s.action == Action::Replace);
                            Ok(Preview { replaced: replaced.map(|s| s.dest.display().to_string()).collect(), plan })
                        }));
                    }
                    Err(e) => self.dialog = Some(Dialog::Message(e)),
                }
            }
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                let name = match self.restore.kind {
                    Kind::New => tr!("Créer le profil", "Create profile"),
                    Kind::Merge => tr!("Compléter le profil", "Add to profile"),
                    Kind::Extract => tr!("Extraire", "Extract"),
                };
                if primary(ui, true, name).clicked() {
                    match self.restore_job() {
                        Ok(r) if matches!(r.mode, Mode::Merge(_)) => self.dialog = Some(Dialog::Merge(Box::new(r))),
                        Ok(r) => self.start_restore(r),
                        Err(e) => self.dialog = Some(Dialog::Message(e)),
                    }
                }
            });
        });
    }

    pub fn start_restore(&mut self, r: Restore) {
        let target = match &r.mode {
            Mode::NewProfile(a) => trf!("le compte {}", "account {}", a.user),
            Mode::Merge(p) | Mode::Extract(p) => p.display().to_string(),
        };
        let name = r.archive.path.file_name().unwrap_or_default().to_string_lossy().into_owned();
        self.restore.plan = None;
        self.restore.checked = None;
        let action = if matches!(r.mode, Mode::Extract(_)) { "Extraction" } else { tr!("Restauration", "Restore") };
        self.begin(action, trf!("{name} vers {target}", "{name} to {target}"), move |job| r.run(job));
        let more = self.opened.archive.as_ref().is_some_and(|a| !a.manifest.apps.is_empty() || !a.manifest.machine.is_empty());
        self.running.as_mut().unwrap().offers_extras = more;
    }
}
