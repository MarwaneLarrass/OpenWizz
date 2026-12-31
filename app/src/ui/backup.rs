//! Écran « Sauvegarder » : choix du profil, des dossiers et des options.

use super::*;
use crate::archive::EXTENSION;
use crate::scan::{Analysis, folder_label};
use crate::settings::{Compression, Preset};
use crate::tasks::{self, Backup};
use crate::volumes;

type Analysed = Result<Analysis, String>;

#[derive(Default)]
pub struct State {
    pub chosen: Option<PathBuf>,
    pub show_unassigned: bool,
    analysis: Option<Analysed>,
    pending: Option<(Arc<Job>, Receiver<Analysed>)>,
    /// Dossiers décochés.
    excluded: Vec<String>,
    protect: bool,
    password: String,
    confirm: String,
}

impl State {
    pub fn poll(&mut self) -> bool {
        if let Some(result) = self.pending.as_ref().and_then(|p| p.1.try_recv().ok()) {
            self.pending = None;
            self.analysis = Some(result);
        }
        self.pending.is_some()
    }

    /// À relancer quand le profil ou les filtres changent.
    pub fn analyse(&mut self, settings: &Settings) {
        if let Some((job, _)) = self.pending.take() {
            job.cancel();
        }
        self.analysis = None;
        let Some(path) = self.chosen.clone() else { return };
        let job = Arc::new(Job::new());
        let (shared, settings) = (job.clone(), settings.clone());
        self.pending = Some((job, background(move || scan::analyse(&path, &settings, &shared))));
    }

    fn password_problem(&self) -> Option<&'static str> {
        match () {
            _ if !self.protect => None,
            _ if self.password.is_empty() => Some(tr!("Écris un mot de passe, ou décoche la protection.", "Enter a password, or turn off password protection.")),
            _ if self.password != self.confirm => Some(tr!("Les deux mots de passe sont différents.", "The two passwords don't match.")),
            _ => None,
        }
    }
}

impl App {
    pub fn add_profile(&mut self, path: &Path) {
        match Profile::from_folder(path) {
            Ok(p) => {
                self.backup.show_unassigned |= !p.assigned;
                self.choose_profile(p.path.clone());
                if !self.profiles.iter().any(|k| scan::same_path(&k.path, &p.path)) {
                    self.profiles.push(p);
                }
            }
            Err(e) => self.folder_refused(path, e),
        }
    }

    /// Profil choisi, s'il appartient à un autre compte et que les droits manquent pour le lire.
    fn chosen_locked(&self) -> bool {
        !self.admin && self.profiles.iter().any(|p| p.other_account() && Some(&p.path) == self.backup.chosen.as_ref())
    }

    fn choose_profile(&mut self, path: PathBuf) {
        self.backup.chosen = Some(path);
        self.backup.excluded.clear();
        self.backup.analyse(&self.settings);
    }

    /// Relit les profils et les disques à part : un domaine injoignable fait attendre longtemps.
    pub fn refresh_profiles(&mut self) {
        self.loading = Some(background(|| (scan::list_profiles(), win::drives())));
    }

    pub fn receive_profiles(&mut self) {
        let Some((profiles, drives)) = self.loading.as_ref().and_then(|rx| rx.try_recv().ok()) else { return };
        self.loading = None;
        self.drives = drives;
        // Un profil choisi à la main hors du dossier des utilisateurs doit rester dans la liste.
        let by_hand = self.profiles.iter().find(|p| Some(&p.path) == self.backup.chosen.as_ref()).cloned();
        self.profiles = profiles;
        if let Some(p) = by_hand.filter(|p| !self.profiles.iter().any(|k| scan::same_path(&k.path, &p.path))) {
            self.profiles.push(p);
        }
        self.restore.suggest(&self.profiles, self.admin);
    }

    pub fn backup_page(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        self.backup_footer(ui, frame);
        page(ui, |ui| {
            title(ui, tr!("Sauvegarder un profil", "Back up a profile"), tr!("Tes fichiers et tes réglages dans une seule archive, à emporter sur un autre ordinateur.", "Your files and settings in a single archive, ready to take to another computer."));
            let height = ui.available_height();
            ui.horizontal_top(|ui| {
                let side = if ui.available_width() < 760.0 { 232.0 } else { 272.0 };
                ui.allocate_ui(vec2(side, height), |ui| ui.vertical(|ui| self.profile_list(ui, frame)));
                ui.add_space(8.0);
                ui.vertical(|ui| {
                    ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                        if self.chosen_locked() {
                            if locked(ui, tr!("Ce profil appartient à un autre compte : le sauvegarder nécessite les droits administrateur.", "This profile belongs to another account. Backing it up requires administrator rights.")) {
                                self.elevate(ui.ctx());
                            }
                            return;
                        }
                        self.open_profile(ui);
                        self.presets(ui);
                        self.folders(ui);
                        self.backup_options(ui);
                        self.extras_options(ui);
                        self.biggest_files(ui);
                    });
                });
            });
        });
    }

    fn profile_list(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        section(ui, tr!("Profil", "Profile"));
        let mut pick = None;
        // Place des boutons sous la liste : la suppression n'est proposée que pour un vrai profil.
        let below = match self.profiles.iter().any(|p| p.assigned && Some(&p.path) == self.backup.chosen.as_ref()) {
            false => 88.0,
            true if self.admin => 132.0,
            true => 188.0,
        };
        let list = ScrollArea::vertical().max_height(ui.available_height() - below).auto_shrink([false, true]);
        list.show(ui, |ui| {
            for p in self.profiles.iter().filter(|p| p.assigned || self.backup.show_unassigned) {
                let selected = self.backup.chosen.as_ref() == Some(&p.path);
                if profile_row(ui, p, selected).clicked() && !selected {
                    pick = Some(p.path.clone());
                }
            }
        });
        if let Some(path) = pick {
            self.choose_profile(path);
        }
        if !self.backup.show_unassigned && self.profiles.iter().any(|p| !p.assigned) {
            let n = self.profiles.iter().filter(|p| !p.assigned).count();
            if ui.button(trf!("Afficher {n} sans compte", "Show {n} without an account")).clicked() {
                self.dialog = Some(Dialog::Unassigned);
            }
        }
        if ui.button(tr!("Choisir un dossier…", "Choose a folder…")).clicked()
            && let Some(path) = rfd::FileDialog::new().set_parent(frame).pick_folder()
        {
            self.add_profile(&path);
        }
        // Un dossier sans compte n'est pas un profil pour Windows : il s'efface comme un dossier ordinaire.
        if let Some(p) = self.profiles.iter().find(|p| p.assigned && Some(&p.path) == self.backup.chosen.as_ref()) {
            let refused = match () {
                _ if p.loaded => tr!("Ce profil est ouvert en ce moment : il ne peut pas être supprimé.", "This profile is in use, so it can't be deleted."),
                _ if !self.admin => needs_admin(),
                _ => "",
            };
            if lockable(ui, tr!("Supprimer ce profil…", "Delete this profile…"), refused).clicked() {
                self.dialog = Some(Dialog::Delete(p.clone()));
            }
            if !refused.is_empty() {
                ui.add(Label::new(RichText::new(refused).small().color(palette(ui).muted)).wrap());
            }
            if !p.loaded && !self.admin && ui.link(restart_text()).clicked() {
                self.elevate(ui.ctx());
            }
        }
    }

    pub fn start_delete(&mut self, p: Profile) {
        let Some(sid) = p.sid else { return };
        // Arrête aussi l'analyse en cours, et un profil effacé ne doit pas rester dans la liste.
        self.backup.chosen = None;
        self.backup.analyse(&self.settings);
        self.begin(tr!("Suppression", "Deletion"), p.path.display().to_string(), move |job| tasks::delete_profile(&sid, job));
        self.running.as_mut().unwrap().deletes = true;
    }

    /// Proposé avant tout réglage : la fenêtre relancée repart des choix par défaut.
    fn open_profile(&mut self, ui: &mut Ui) {
        let open = !self.admin && self.profiles.iter().any(|p| p.loaded && Some(&p.path) == self.backup.chosen.as_ref());
        let text = tr!("Ce profil est ouvert en ce moment. Copier aussi ses réglages Windows et les fichiers utilisés par d'autres programmes nécessite les droits administrateur : l'application passe alors par un cliché du disque.", "This profile is in use. Copying its Windows settings and files used by other programs too requires administrator rights: the app then reads from a snapshot of the drive.");
        if open && locked(ui, text) {
            self.elevate(ui.ctx());
        }
    }

    /// Choix de départ, en un clic.
    fn presets(&mut self, ui: &mut Ui) {
        let mut chosen = None;
        card(ui, |ui| {
            section(ui, tr!("Que veux-tu emporter ?", "What do you want to take?"));
            ui.horizontal_wrapped(|ui| {
                for (value, name, text) in Preset::all() {
                    if ui.selectable_label(self.settings.preset == value, name).on_hover_text(text).clicked() {
                        chosen = Some(value);
                    }
                }
            });
            let text = Preset::all().into_iter().find(|p| p.0 == self.settings.preset).map_or("", |p| p.2);
            ui.add(Label::new(RichText::new(text).color(palette(ui).muted)).wrap());
        });
        if let Some(preset) = chosen {
            (self.settings.preset, self.settings.skip_caches) = (preset, preset.skips_caches());
            self.save_settings();
            self.backup.analyse(&self.settings);
        }
    }

    fn folders(&mut self, ui: &mut Ui) {
        let mut add_outside = None;
        let analysis = match &self.backup.analysis {
            Some(Ok(a)) => a,
            Some(Err(e)) => return notice(ui, e),
            None => {
                card(ui, |ui| match &self.backup.pending {
                    Some((job, _)) => {
                        ui.horizontal(|ui| {
                            ui.spinner();
                            let files = format::number(job.files.load(Relaxed));
                            ui.label(trf!("Analyse du profil : {files} fichiers, {}", "Scanning the profile: {files} files, {}", format::size(job.done.load(Relaxed))));
                        });
                    }
                    None => {
                        section(ui, tr!("Choisis un profil à gauche", "Choose a profile on the left"));
                        muted(ui, tr!("Son contenu s'affichera ici, dossier par dossier. Tu pourras décocher ce que tu ne veux pas emporter.", "Its contents will appear here, folder by folder. You can untick anything you don't want to take."));
                    }
                });
                return;
            }
        };
        let excluded = &mut self.backup.excluded;
        let total = analysis.kept(excluded);
        let estimate = total.estimate(self.settings.compression != Compression::None);
        let unticked = analysis.kept(&[]).bytes - total.bytes;
        card(ui, |ui| {
            section(ui, tr!("Aperçu : rien n'a encore été copié", "Preview: nothing has been copied yet"));
            ui.columns(4, |c| {
                for (ui, (name, value)) in c.iter_mut().zip([
                    (tr!("À sauvegarder", "To back up"), format::size(total.bytes)),
                    (tr!("Laissé de côté", "Left out"), format::size(analysis.filtered + analysis.caches + unticked)),
                    (tr!("OneDrive en ligne", "OneDrive online"), trf!("{} ignorés", "{} skipped", format::number(analysis.online_only))),
                    (tr!("Archive estimée", "Estimated archive"), format::size(estimate)),
                ]) {
                    ui.spacing_mut().item_spacing.y = 2.0;
                    ui.add(Label::new(RichText::new(name).small().color(palette(ui).muted)).truncate()).on_hover_text(name);
                    ui.add(Label::new(strong(value).size(18.0)).truncate());
                }
            });
            ui.add_space(4.0);
            let width = ui.available_width();
            kinds_bar(ui, &total.kinds, total.bytes, vec2(width, 14.0));
            ui.add_space(4.0);
            let mut order: Vec<usize> = (0..total.kinds.len()).filter(|&k| total.kinds[k] > 0).collect();
            order.sort_by_key(|&k| std::cmp::Reverse(total.kinds[k]));
            ui.columns(4, |c| {
                for (n, &k) in order.iter().enumerate() {
                    let ui = &mut c[n % 4];
                    ui.spacing_mut().item_spacing = vec2(6.0, 1.0);
                    ui.horizontal(|ui| {
                        ui.spacing_mut().interact_size.y = 18.0;
                        let (dot, _) = ui.allocate_exact_size(vec2(9.0, 9.0), Sense::hover());
                        ui.painter().circle_filled(dot.center(), 4.5, palette(ui).kinds[k]);
                        ui.add(Label::new(RichText::new(scan::kinds()[k]).small().color(palette(ui).muted)).truncate());
                    });
                    ui.label(strong(format::size(total.kinds[k])));
                    ui.add_space(6.0);
                }
            });
        });
        let outside: Vec<String> = analysis.outside.iter().map(|p| p.to_string_lossy().into_owned()).filter(|p| !self.settings.include.contains(p)).collect();
        if !outside.is_empty() {
            notice(ui, &trf!("Des dossiers personnels sont rangés hors du profil et ne sont pas compris : {}.", "Some personal folders are stored outside the profile and aren't included: {}.", outside.join(", ")));
            add_outside = ui.button(tr!("Les emporter aussi", "Include them too")).clicked().then_some(outside);
        }
        card(ui, |ui| {
            ui.horizontal(|ui| {
                section(ui, tr!("Contenu", "Contents"));
                ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                    if !excluded.is_empty() && ui.link(tr!("Tout cocher", "Select all")).clicked() {
                        excluded.clear();
                    }
                });
            });
            ui.spacing_mut().interact_size.y = 24.0;
            let most = analysis.folders.first().map_or(1, |f| f.bytes);
            for f in &analysis.folders {
                ui.horizontal(|ui| {
                    let mut on = !excluded.contains(&f.name);
                    let narrow = ui.available_width() < 480.0;
                    let name_width = ui.available_width() - if narrow { 200.0 } else { 300.0 };
                    // Les réglages Windows et les dossiers en plus se retirent dans « Réglages », pas ici.
                    let fixed = f.name.is_empty() || f.name == "+";
                    let left = Layout::left_to_right(Align::Center);
                    ui.allocate_ui_with_layout(vec2(name_width, 24.0), left, |ui| {
                        ui.set_width(name_width);
                        if ui.add_enabled(!fixed, Checkbox::new(&mut on, Atom::from(folder_label(&f.name)).atom_shrink(true))).changed() {
                            if on { excluded.retain(|e| *e != f.name) } else { excluded.push(f.name.clone()) }
                        }
                    });
                    kinds_bar(ui, if on { &f.kinds } else { &[0; 8] }, most, vec2(110.0, 7.0));
                    ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                        ui.allocate_ui_with_layout(vec2(78.0, 24.0), Layout::right_to_left(Align::Center), |ui| {
                            ui.set_width(78.0);
                            ui.label(strong(format::size(f.bytes)));
                        });
                        if !narrow {
                            ui.label(RichText::new(format::count(f.files, tr!("fichier", "file"))).small().color(palette(ui).muted));
                        }
                    });
                });
            }
        });
        let mut notes = vec![];
        if !analysis.browsers.is_empty() && !excluded.iter().any(|e| e == "AppData") {
            notes.push(browser_warning(&analysis.browsers));
        }
        if analysis.filtered > 0 {
            notes.push(trf!("{} laissés de côté par ton choix et par les réglages.", "{} left out by your choice and the settings.", format::size(analysis.filtered)));
        }
        if analysis.caches > 0 {
            notes.push(trf!("{} de caches et de fichiers temporaires laissés de côté.", "{} of caches and temporary files left out.", format::size(analysis.caches)));
        }
        if analysis.online_only > 0 {
            notes.push(trf!("{} en ligne seulement (OneDrive), non copiés.", "{} online only (OneDrive), not copied.", format::count(analysis.online_only, tr!("fichier", "file"))));
        }
        if analysis.unreadable > 0 {
            let advice = if self.admin { tr!("Le journal de la sauvegarde en donnera la liste.", "The backup log will list them.") } else { tr!("Relance en administrateur pour les inclure.", "Restart as administrator to include them.") };
            notes.push(trf!("Dossiers illisibles : {}. {advice}", "Unreadable folders: {}. {advice}", analysis.unreadable));
        }
        for note in notes {
            ui.add(Label::new(RichText::new(note).color(palette(ui).muted)).wrap());
        }
        if let Some(outside) = add_outside {
            self.settings.include.extend(outside);
            self.save_settings();
            self.backup.analyse(&self.settings);
        }
    }

    fn biggest_files(&self, ui: &mut Ui) {
        let Some(Ok(analysis)) = &self.backup.analysis else { return };
        if analysis.biggest.is_empty() {
            return;
        }
        card(ui, |ui| {
            section(ui, tr!("Plus gros fichiers", "Largest files"));
            ui.spacing_mut().interact_size.y = 20.0;
            for (path, bytes) in &analysis.biggest {
                ui.horizontal(|ui| {
                    ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                        ui.label(strong(format::size(*bytes)));
                        ui.with_layout(Layout::left_to_right(Align::Center), |ui| {
                            ui.add(Label::new(RichText::new(path).color(palette(ui).muted)).truncate()).on_hover_text(path);
                        });
                    });
                });
            }
        });
    }

    fn backup_options(&mut self, ui: &mut Ui) {
        card(ui, |ui| {
            section(ui, "Options");
            let mut changed = false;
            ui.horizontal(|ui| {
                ui.label("Compression");
                for (value, name) in Compression::all() {
                    changed |= ui.selectable_value(&mut self.settings.compression, value, name).changed();
                }
            });
            changed |= ui.checkbox(&mut self.settings.verify, tr!("Relire l'archive à la fin pour vérifier chaque fichier", "Read the archive back at the end to check every file")).changed();
            changed |= ui.checkbox(&mut self.settings.split, tr!("Découper en morceaux de 4 Go, pour une clé USB", "Split into 4 GB parts, for a USB stick")).changed();
            let caches = ui.checkbox(&mut self.settings.skip_caches, tr!("Laisser de côté les caches et les fichiers temporaires", "Leave out caches and temporary files")).changed();
            if changed || caches {
                self.save_settings();
            }
            if caches {
                self.backup.analyse(&self.settings);
            }
            ui.checkbox(&mut self.backup.protect, tr!("Protéger par un mot de passe", "Protect with a password"));
            if self.backup.protect {
                field(ui, tr!("Mot de passe", "Password"), &mut self.backup.password, true);
                field(ui, tr!("Encore une fois", "Confirm password"), &mut self.backup.confirm, true);
                muted(ui, tr!("Sans ce mot de passe, personne ne pourra rouvrir l'archive, toi non plus.", "Without this password, nobody can open the archive again, not even you."));
            }
        });
    }

    /// Applications et réglages de l'ordinateur, ajoutés à côté des fichiers.
    fn extras_options(&mut self, ui: &mut Ui) {
        let mut restart = false;
        card(ui, |ui| {
            section(ui, tr!("Applications, réseau et périphériques", "Apps, network and devices"));
            let s = &mut self.settings;
            let mut changed = false;
            let missing = tr!("winget est absent de cet ordinateur.", "winget isn't on this computer.");
            ui.add_enabled_ui(self.winget, |ui| {
                changed |= ui.checkbox(&mut s.take_apps, tr!("Liste des applications installées, pour les réinstaller avec winget", "List of installed apps, to reinstall them with winget")).on_disabled_hover_text(missing).changed();
            });
            changed |= ui.checkbox(&mut s.take_devices, tr!("Lecteurs réseau, imprimantes, polices et plan d'alimentation", "Network drives, printers, fonts and power plan")).changed();
            changed |= ui.checkbox(&mut s.take_wifi, tr!("Réseaux Wi-Fi", "Wi-Fi networks")).changed();
            if s.take_wifi && self.admin && !self.backup.protect {
                notice(ui, tr!("Les mots de passe Wi-Fi seront lisibles par toute personne qui ouvre l'archive. Protège-la par un mot de passe.", "Anyone who opens the archive will be able to read the Wi-Fi passwords. Protect it with a password."));
            }
            if !self.admin && (s.take_wifi || s.take_devices) {
                let text = tr!("Les mots de passe Wi-Fi et les réglages détaillés du plan d'alimentation nécessitent les droits administrateur. Sans eux, seuls les noms sont gardés.", "Wi-Fi passwords and detailed power plan settings require administrator rights. Without them, only the names are kept.");
                restart = locked(ui, text);
            }
            if changed {
                self.save_settings();
            }
        });
        if restart {
            self.elevate(ui.ctx());
        }
    }

    fn backup_footer(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        let refused = if self.chosen_locked() { needs_admin() } else { "" };
        let problem = self.backup.password_problem().or(Some(refused).filter(|r| !r.is_empty()));
        let summary = self.backup.analysis.as_ref().and_then(|a| a.as_ref().ok()).map(|a| {
            let kept = a.kept(&self.backup.excluded);
            let estimate = kept.estimate(self.settings.compression != Compression::None);
            (format!("{}, {}", format::count(kept.files, tr!("fichier", "file")), format::size(kept.bytes)), trf!("Archive d'environ {}", "Archive of about {}", format::size(estimate)))
        });
        footer(ui, |ui| {
            match (&summary, problem) {
                (_, Some(text)) => _ = ui.label(RichText::new(text).color(palette(ui).warn)),
                (Some((content, estimate)), _) => {
                    ui.label(strong(content));
                    muted(ui, estimate);
                }
                _ => _ = muted(ui, tr!("Aucun profil choisi.", "No profile chosen.")),
            }
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                if primary(ui, problem.is_none() && self.backup.chosen.is_some(), tr!("Sauvegarder…", "Back up…")).clicked() {
                    self.choose_destination(frame);
                }
                let update = Button::new(tr!("Mettre à jour…", "Update…"));
                let text = tr!("Ajoute à une archive existante les fichiers nouveaux ou modifiés, sans recopier le reste", "Adds new or changed files to an existing archive, without copying the rest again");
                if ui.add_enabled(problem.is_none() && self.backup.chosen.is_some(), update).on_hover_text(text).clicked() {
                    let dialog = rfd::FileDialog::new().set_parent(frame).add_filter(tr!("Archive de profil", "Profile archive"), &["zip"]);
                    if let Some(archive) = dialog.pick_file() {
                        self.launch_backup(archive, true);
                    }
                }
            });
        });
    }

    fn choose_destination(&mut self, frame: &eframe::Frame) {
        let Some(profile) = self.profiles.iter().find(|p| Some(&p.path) == self.backup.chosen.as_ref()) else { return };
        let name = format!("{}-{}{EXTENSION}", profile.user, format::file_date(std::time::SystemTime::now()));
        let dialog = rfd::FileDialog::new().set_parent(frame).set_file_name(name).add_filter(tr!("Archive de profil", "Profile archive"), &["zip"]);
        let Some(asked) = dialog.save_file() else { return };
        let dest = with_extension(&asked);
        // Windows a déjà posé la question pour le nom exact, pas pour les morceaux ni pour l'extension ajoutée.
        let confirmed = dest == asked && dest.is_file();
        if !confirmed && !volumes::existing(&dest).is_empty() {
            self.dialog = Some(Dialog::Replace(dest));
        } else {
            self.start_backup(dest);
        }
    }

    pub fn start_backup(&mut self, dest: PathBuf) {
        self.launch_backup(dest, false);
    }

    fn launch_backup(&mut self, dest: PathBuf, update: bool) {
        let Some(profile) = self.profiles.iter().find(|p| Some(&p.path) == self.backup.chosen.as_ref()).cloned() else { return };
        let b = Backup {
            settings: Settings { history: vec![], ..self.settings.clone() },
            excluded: self.backup.excluded.clone(),
            password: self.backup.protect.then(|| self.backup.password.clone()),
            update,
            profile,
            dest,
        };
        let detail = trf!("{} vers {}", "{} to {}", b.profile.user, b.dest.display());
        self.begin(tr!("Sauvegarde", "Backup"), detail, move |job| tasks::backup(&b, job));
    }
}

pub fn with_extension(path: &Path) -> PathBuf {
    let text = path.to_string_lossy();
    if text.to_lowercase().ends_with(EXTENSION) {
        return path.to_path_buf();
    }
    let cut = if text.to_lowercase().ends_with(".zip") { &text[..text.len() - 4] } else { &text };
    PathBuf::from(format!("{cut}{EXTENSION}"))
}

fn profile_row(ui: &mut Ui, p: &Profile, selected: bool) -> Response {
    let tag = match () {
        _ if p.loaded => tr!("Session ouverte", "Signed in"),
        _ if !p.assigned => tr!("Sans compte", "No account"),
        _ => "",
    };
    let used = p.last_used.map_or(tr!("Dernière utilisation inconnue", "Last used: unknown").into(), |t| trf!("Utilisé le {}", "Last used {}", format::date(t)));
    let owner = if p.domain.is_empty() { p.user.clone() } else { format!("{}\\{}", p.domain, p.user) };
    person(ui, selected, &p.user, [p.path.display().to_string(), used], tag).on_hover_text(owner)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn archive_name_always_ends_the_same_way() {
        for name in [r"D:\a", r"D:\a.zip", r"D:\a.trans.zip"] {
            assert_eq!(with_extension(Path::new(name)), Path::new(r"D:\a.trans.zip"));
        }
    }
}
