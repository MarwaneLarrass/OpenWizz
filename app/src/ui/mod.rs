//! Fenêtre principale : navigation, tâche en cours et dialogues.

mod backup;
mod explorer;
mod extras;
mod pages;
mod restore;
mod theme;

pub use backup::with_extension;

use crate::archive::{Archive, OpenError};
use crate::format;
use crate::job::{Answer, Job, Level, Report, cancelled_text};
use crate::lang::{self, Lang};
use crate::scan::{self, Profile};
use crate::settings::{HistoryEntry, Settings};
use crate::tasks::{Mode, Restore};
use crate::updater;
use crate::win;
use eframe::egui::*;
use std::os::windows::process::CommandExt;
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::sync::atomic::Ordering::Relaxed;
use std::sync::mpsc::{Receiver, channel};
use std::time::Duration;
use theme::*;

#[derive(Clone, Copy, PartialEq)]
pub enum Page {
    Home,
    Backup,
    Restore,
    Explorer,
    Extras,
    History,
    Settings,
}

/// Écran, icône, nom affiché, et nom pour `--page`.
fn pages() -> [(Page, char, &'static str, &'static str); 7] {
    [
        (Page::Home, '\u{E80F}', tr!("Accueil", "Home"), "accueil"),
        (Page::Backup, '\u{E74E}', tr!("Sauvegarder", "Back up"), "sauvegarder"),
        (Page::Restore, '\u{E777}', tr!("Restaurer", "Restore"), "restaurer"),
        (Page::Explorer, '\u{E8B7}', tr!("Explorer une archive", "Browse an archive"), "explorer"),
        (Page::Extras, '\u{E71D}', tr!("Applications et réseau", "Apps and network"), "applications"),
        (Page::History, '\u{E81C}', tr!("Historique", "History"), "historique"),
        (Page::Settings, '\u{E713}', tr!("Réglages", "Settings"), "reglages"),
    ]
}

/// Arguments de la fenêtre. L'application se les donne à elle-même, en redémarrant avec d'autres droits.
#[derive(Default, clap::Args)]
pub struct Args {
    #[arg(long, hide = true)]
    pub page: Option<String>,
    #[arg(long, hide = true)]
    pub profile: Option<PathBuf>,
    #[arg(long, hide = true)]
    pub open: Option<PathBuf>,
    #[arg(long, hide = true)]
    pub screenshot: Option<PathBuf>,
    #[arg(long, hide = true)]
    pub demo: Option<String>,
    /// Une archive glissée sur l'icône de l'application s'ouvre directement.
    #[arg(hide = true)]
    pub dropped: Option<PathBuf>,
}

enum Dialog {
    Message(String),
    /// Refus de Windows que la relance en administrateur peut lever.
    Elevate(String),
    Cancel,
    Unassigned,
    Replace(PathBuf),
    Merge(Box<Restore>),
    Delete(Profile),
}

struct Running {
    job: Arc<Job>,
    action: String,
    detail: String,
    recorded: bool,
    /// Suppression d'un profil : Windows ne sait pas l'interrompre.
    deletes: bool,
    /// L'archive restaurée apporte aussi des applications ou des réglages.
    offers_extras: bool,
}

/// Archive ouverte, partagée entre « Restaurer » et « Explorer ».
#[derive(Default)]
struct Opened {
    path: Option<PathBuf>,
    archive: Option<Archive>,
    pending: Option<Receiver<Result<Archive, OpenError>>>,
    password: String,
    asks_password: bool,
    error: Option<String>,
}

pub struct App {
    page: Page,
    settings: Settings,
    admin: bool,
    windows: String,
    profiles: Vec<Profile>,
    drives: Vec<win::Drive>,
    loading: Option<Receiver<(Vec<Profile>, Vec<win::Drive>)>>,
    backup: backup::State,
    opened: Opened,
    restore: restore::State,
    explorer: explorer::State,
    extras: extras::State,
    winget: bool,
    types_text: String,
    running: Option<Running>,
    dialog: Option<Dialog>,
    screenshot: Option<PathBuf>,
    frames: u32,
    logo: TextureHandle,
    /// Écran affiché et moment où il est apparu, pour le fondu.
    view: (Page, bool, f64),
    window_title: String,
    update: Option<updater::Status>,
    update_pending: Option<Receiver<updater::Status>>,
}

/// Lance un calcul dans un fil séparé et rend de quoi lire son résultat.
fn background<T: Send + 'static>(work: impl FnOnce() -> T + Send + 'static) -> Receiver<T> {
    let (tx, rx) = channel();
    std::thread::spawn(move || tx.send(work()));
    rx
}

/// Avertissement commun à la sauvegarde, à la restauration et à la ligne de commande.
pub fn browser_warning(names: &[&str]) -> String {
    trf!(
        "{} : Windows chiffre les mots de passe et les cookies enregistrés pour ce seul ordinateur (DPAPI). Ils ne s'ouvriront pas sur un autre. Avant de changer d'ordinateur, active la synchronisation du navigateur ou exporte les mots de passe en CSV.",
        "{}: Windows encrypts saved passwords and cookies for this computer only (DPAPI). They won't open on another one. Before you change computers, turn on browser sync or export the passwords to CSV.",
        names.join(", ")
    )
}

fn needs_admin() -> &'static str {
    tr!("Nécessite les droits administrateur.", "Requires administrator rights.")
}

fn show_in_explorer(path: &Path) {
    let mut command = win::windows_program("explorer.exe");
    if path.is_dir() {
        command.arg(path);
    } else {
        command.raw_arg(format!("/select,\"{}\"", path.display()));
    }
    let _ = command.spawn();
}

/// Ouvre une page de l'application (`https:`, `ms-settings:`) par l'Explorateur, donc sans lui passer les droits administrateur.
fn open_page(address: &'static str) {
    let _ = win::windows_program("explorer.exe").arg(address).spawn();
}

impl App {
    pub fn new(cc: &eframe::CreationContext, args: Args) -> Self {
        let settings = Settings::load();
        lang::set(settings.language.unwrap_or_else(Lang::of_windows));
        install(&cc.egui_ctx, settings.dark);
        let icon = window_icon();
        let logo = ColorImage::from_rgba_unmultiplied([icon.width as usize, icon.height as usize], &icon.rgba);
        let mut app = Self {
            page: Page::Home,
            admin: win::is_admin(),
            windows: win::windows_version(),
            profiles: vec![],
            drives: vec![],
            loading: None,
            backup: Default::default(),
            opened: Default::default(),
            restore: Default::default(),
            explorer: Default::default(),
            extras: Default::default(),
            winget: crate::software::available(),
            types_text: settings.exclude_types.join(" "),
            running: None,
            dialog: None,
            screenshot: args.screenshot,
            frames: 0,
            logo: cc.egui_ctx.load_texture("logo", logo, TextureOptions::LINEAR),
            view: (Page::Home, false, 0.0),
            window_title: String::new(),
            update: None,
            update_pending: None,
            settings,
        };
        app.refresh_profiles();
        if let Some(p) = args.page.and_then(|name| pages().into_iter().find(|p| p.3 == name)) {
            app.page = p.0;
        }
        if let Some(path) = args.profile {
            app.add_profile(&path);
        }
        if args.dropped.is_some() {
            app.page = Page::Restore;
        }
        if let Some(path) = args.open.or(args.dropped) {
            app.open_archive(path);
        }
        #[cfg(debug_assertions)]
        if let Some(kind) = args.demo {
            app.demo(&kind);
        }
        app
    }

    /// Écrans difficiles à provoquer, pour les contrôler pendant le développement.
    #[cfg(debug_assertions)]
    fn demo(&mut self, kind: &str) {
        self.settings.dark = kind.contains("sombre");
        self.admin |= kind.contains("admin");
        if !["encours", "question", "fini"].iter().any(|k| kind.contains(k)) {
            return;
        }
        let finished = kind.contains("fini");
        let asks = kind.contains("question");
        self.begin("Sauvegarde", "Démonstration".into(), move |job| {
            job.step("Recherche des fichiers", 0);
            job.step("Création de l'archive", 8_000_000_000);
            job.warn("Exemple d'avertissement : un fichier n'a pas été copié.");
            job.files.store(12_480, Relaxed);
            job.done.store(3_100_000_000, Relaxed);
            job.state().step_started = std::time::Instant::now().checked_sub(Duration::from_secs(95));
            job.current(r"Pictures\Vacances\2025\Bretagne\IMG_2041.jpg");
            if asks {
                job.ask(r"Documents\Comptes 2025.xlsx", "Le fichier est utilisé par un autre programme.");
            }
            while !finished {
                job.check()?;
                std::thread::sleep(Duration::from_millis(50));
            }
            let facts = [("Fichiers copiés", "12 480"), ("Données", "7,5 Go"), ("Taille de l'archive", "5,1 Go"), ("Vérification", "réussie")];
            let facts = facts.iter().map(|(a, b)| (a.to_string(), b.to_string())).collect();
            Ok(Report { title: "Profil sauvegardé".into(), facts, path: Some(r"D:\exemple.trans.zip".into()), warnings: 1, restart: false })
        });
        self.running.as_mut().unwrap().recorded = true;
    }

    fn begin(&mut self, action: &str, detail: String, work: impl FnOnce(&Job) -> Result<Report, String> + Send + 'static) {
        self.running = Some(Running { job: Job::spawn(work), action: action.into(), detail, recorded: false, deletes: false, offers_extras: false });
    }

    fn open_archive(&mut self, path: PathBuf) {
        let same = self.opened.path.as_ref() == Some(&path);
        let password = if same { std::mem::take(&mut self.opened.password) } else { String::new() };
        let target = path.clone();
        self.opened = Opened { path: Some(path), asks_password: same && self.opened.asks_password, ..Default::default() };
        self.restore.plan = None;
        self.opened.pending = Some(background(move || Archive::open(&target, Some(password.as_str()).filter(|p| !p.is_empty()))));
    }

    fn choose_archive(&mut self, frame: &eframe::Frame) {
        let dialog = rfd::FileDialog::new().set_parent(frame).add_filter(tr!("Archive de profil", "Profile archive"), &["zip", "001"]);
        if let Some(path) = dialog.pick_file() {
            self.open_archive(path);
        }
    }

    /// Récupère les résultats des fils séparés. Vrai tant qu'il en reste à venir.
    fn poll(&mut self) -> bool {
        self.receive_profiles();
        let finished = self.running.as_ref().filter(|r| !r.recorded).and_then(|r| r.job.state().result.clone());
        if let (Some(result), Some(run)) = (finished, &mut self.running) {
            run.recorded = true;
            let (ok, path, detail) = match result {
                Ok(r) => {
                    // Une archive mise à jour ou remplacée doit être relue avant de resservir.
                    if r.path.is_some() && r.path == self.opened.path {
                        self.opened = Opened::default();
                    }
                    (true, r.path, run.detail.clone())
                }
                Err(e) => (false, None, format!("{} — {e}", run.detail)),
            };
            self.settings.remember(HistoryEntry {
                when: format::now_unix(),
                action: run.action.clone(),
                detail,
                path,
                seconds: run.job.started.elapsed().as_secs(),
                ok,
                log: run.job.log_text(),
            });
            self.save_settings();
            self.refresh_profiles();
        }
        if let Some(result) = self.opened.pending.as_ref().and_then(|rx| rx.try_recv().ok()) {
            self.opened.pending = None;
            match result {
                Ok(archive) => {
                    self.opened.asks_password = false;
                    self.restore.prepare(&archive, self.admin);
                    self.restore.suggest(&self.profiles, self.admin);
                    self.explorer = explorer::State::new(&archive);
                    self.extras = extras::State::new(&archive.manifest);
                    self.opened.archive = Some(archive);
                }
                Err(OpenError::NeedPassword) => self.opened.asks_password = true,
                Err(OpenError::WrongPassword) => {
                    self.opened.asks_password = true;
                    self.opened.error = Some(tr!("Mot de passe refusé.", "Wrong password.").into());
                }
                Err(OpenError::Other(e)) => self.opened.error = Some(e),
            }
        }
        if let Some(status) = self.update_pending.as_ref().and_then(|rx| rx.try_recv().ok()) {
            (self.update, self.update_pending) = (Some(status), None);
        }
        let waiting = self.backup.poll() | self.restore.poll();
        waiting || self.update_pending.is_some() || self.loading.is_some() || self.opened.pending.is_some() || self.running.as_ref().is_some_and(|r| r.job.state().result.is_none())
    }

    fn save_settings(&mut self) {
        // Une capture d'écran automatique ne doit rien changer aux réglages.
        if self.screenshot.is_none()
            && let Err(e) = self.settings.save()
        {
            self.dialog = Some(Dialog::Message(trf!("Les réglages n'ont pas pu être enregistrés : {e}", "Couldn't save the settings: {e}")));
        }
    }

    fn elevate(&mut self, ctx: &Context) {
        let page = pages().iter().find(|p| p.0 == self.page).map_or("accueil", |p| p.3);
        let mut args = vec!["--page".to_string(), page.into()];
        if let Some(p) = &self.backup.chosen {
            args.extend(["--profile".into(), p.to_string_lossy().into()]);
        }
        if let Some(p) = &self.opened.path {
            args.extend(["--open".into(), p.to_string_lossy().into()]);
        }
        if win::relaunch_as_admin(&args) {
            ctx.send_viewport_cmd(ViewportCommand::Close);
        } else {
            let text = tr!("L'application n'a pas redémarré : la demande de droits a été refusée, ou Windows l'a bloquée. Rien n'a changé.", "The app didn't restart: the request for rights was declined, or Windows blocked it. Nothing has changed.");
            self.dialog = Some(Dialog::Message(text.into()));
        }
    }

    /// Un dossier refusé faute de droits propose la relance ; une autre erreur s'affiche telle quelle.
    fn folder_refused(&mut self, path: &Path, error: String) {
        let rights = !self.admin && std::fs::read_dir(path).is_err_and(|e| e.kind() == std::io::ErrorKind::PermissionDenied);
        self.dialog = Some(if rights { Dialog::Elevate(error) } else { Dialog::Message(error) });
    }

    /// Bandeau affiché sur tous les écrans tant que les droits administrateur manquent.
    fn admin_banner(&mut self, ui: &mut Ui) {
        let p = palette(ui);
        let busy = self.busy();
        let frame = Frame::new().fill(p.warn).inner_margin(Margin::symmetric(28, 10));
        Panel::top("droits").frame(frame).show_separator_line(false).show(ui, |ui| {
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                let button = Button::new(strong(restart_text()).color(p.warn)).fill(p.warn_soft).stroke(Stroke::NONE);
                let r = ui.add_enabled(!busy, button).on_disabled_hover_text(tr!("Attends la fin de l'opération en cours.", "Wait for the current operation to finish."));
                if r.clicked() {
                    self.elevate(ui.ctx());
                }
                ui.with_layout(Layout::left_to_right(Align::Center), |ui| {
                    ui.label(icon(LOCK, 20.0).color(p.warn_soft));
                    ui.add_space(4.0);
                    ui.vertical(|ui| {
                        ui.spacing_mut().item_spacing.y = 1.0;
                        ui.label(strong(tr!("Mode limité : sans droits administrateur", "Limited mode: no administrator rights")).size(15.0).color(p.warn_soft));
                        let text = tr!("Impossible de copier les fichiers ouverts (cliché du disque), de créer ou de supprimer un profil Windows, et d'accéder aux autres comptes.", "Can't copy open files (drive snapshot), create or delete a Windows profile, or access other accounts.");
                        ui.add(Label::new(RichText::new(text).small().color(p.warn_soft)).wrap());
                    });
                });
            });
        });
    }

    // ------------------------------------------------------------ navigation

    fn sidebar(&mut self, ui: &mut Ui) {
        // Une tâche finie laisse circuler ; une tâche en cours garde son écran.
        let busy = self.busy();
        let frame = Frame::new().fill(palette(ui).sidebar).inner_margin(Margin::symmetric(12, 18));
        let panel = Panel::left("navigation").exact_size(226.0).resizable(false).show_separator_line(false).frame(frame);
        panel.show(ui, |ui| {
            ui.horizontal(|ui| {
                ui.add_space(8.0);
                ui.image((self.logo.id(), Vec2::splat(32.0)));
                ui.label(strong(crate::APP).size(20.0).color(NAV_LIGHT));
            });
            ui.add_space(16.0);
            ui.spacing_mut().item_spacing.y = 4.0;
            for (page, code, name, _) in pages() {
                if nav(ui, code, name, self.page == page && self.running.is_none(), !busy).clicked() {
                    self.running = None;
                    self.page = page;
                }
            }
            ui.with_layout(Layout::bottom_up(Align::Min), |ui| {
                let (code, name) = if self.settings.dark { ('\u{E706}', tr!("Thème clair", "Light theme")) } else { ('\u{E708}', tr!("Thème sombre", "Dark theme")) };
                if nav(ui, code, name, false, true).clicked() {
                    self.settings.dark = !self.settings.dark;
                    self.save_settings();
                }
                if self.admin {
                    ui.horizontal(|ui| {
                        ui.add_space(16.0);
                        ui.label(icon('\u{EA18}', 14.0).color(NAV_SOFT));
                        ui.label(RichText::new(tr!("Mode administrateur actif", "Administrator mode is on")).small().color(NAV_SOFT));
                    });
                }
            });
        });
    }

    fn busy(&self) -> bool {
        self.running.as_ref().is_some_and(|r| r.job.state().result.is_none())
    }

    // ------------------------------------------------------------ tâche en cours

    fn running_page(&mut self, ui: &mut Ui) {
        let Some(run) = &self.running else { return };
        let (job, action, detail) = (run.job.clone(), run.action.clone(), run.detail.clone());
        let deletes = run.deletes;
        let result = job.state().result.clone();
        if let Some(result) = result {
            return self.result_page(ui, &job, result);
        }
        footer(ui, |ui| {
            muted(ui, tr!("L'ordinateur doit rester allumé jusqu'à la fin.", "Keep the computer on until this finishes."));
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                let stopping = job.cancelled();
                if !deletes && ui.add_enabled(!stopping, Button::new(if stopping { tr!("Arrêt en cours…", "Stopping…") } else { tr!("Annuler", "Cancel") })).clicked() {
                    self.dialog = Some(Dialog::Cancel);
                }
            });
        });
        page(ui, |ui| {
            title(ui, &trf!("{action} en cours", "{action} in progress"), &detail);
            let (step, current, begun) = {
                let s = job.state();
                (s.step.clone(), s.current.clone(), s.step_started.unwrap_or(job.started))
            };
            let (done, total, files) = (job.done.load(Relaxed), job.total.load(Relaxed), job.files.load(Relaxed));
            card(ui, |ui| {
                let fraction = job.progress();
                ui.horizontal(|ui| {
                    section(ui, &step);
                    ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                        if total > 0 {
                            ui.label(strong(trf!("{:.0} %", "{:.0}%", (fraction * 100.0).floor())).size(28.0));
                        } else {
                            ui.spinner();
                        }
                    });
                });
                let color = palette(ui).data;
                bar(ui, fraction, vec2(ui.available_width(), 12.0), color);
                ui.add_space(8.0);
                // Les premières secondes ne disent rien de fiable sur la vitesse.
                let seconds = begun.elapsed().as_secs_f64();
                let items = job.state().items;
                let speed = if items {
                    0.0
                } else if seconds > 2.0 { done as f64 / seconds } else { 0.0 };
                let left = if speed > 0.0 && total > 0 { format::duration((total.saturating_sub(done) as f64 / speed) as u64) } else { "—".into() };
                ui.columns(4, |c| {
                    for (ui, (name, value)) in c.iter_mut().zip([
                        (tr!("Données", "Data"), if items {
                            trf!("{done} sur {total}", "{done} of {total}")
                        } else if total > 0 { trf!("{} sur {}", "{} of {}", format::size(done), format::size(total)) } else { format::size(done) }),
                        (tr!("Fichiers", "Files"), format::number(files)),
                        (tr!("Vitesse", "Speed"), if speed > 0.0 { format!("{}/s", format::size(speed as u64)) } else { "—".into() }),
                        (tr!("Temps restant", "Time left"), left),
                    ]) {
                        ui.spacing_mut().item_spacing.y = 2.0;
                        muted(ui, name);
                        ui.add(Label::new(strong(value).size(16.0)).truncate());
                    }
                });
                ui.add_space(6.0);
                let elapsed = trf!("Commencé il y a {}", "Started {} ago", format::duration(job.started.elapsed().as_secs()));
                let current = RichText::new(if current.is_empty() { &elapsed } else { &current }).small().color(palette(ui).muted);
                ui.add(Label::new(current).truncate()).on_hover_text(elapsed);
            });
            ui.add_space(8.0);
            section(ui, tr!("Journal", "Log"));
            log(ui, &job);
        });
    }

    fn result_page(&mut self, ui: &mut Ui, job: &Job, result: Result<Report, String>) {
        let (mut close, mut extras) = (false, false);
        let more = self.running.as_ref().is_some_and(|r| r.offers_extras);
        let deleted = self.running.as_ref().filter(|r| r.deletes).map(|r| r.detail.clone());
        footer(ui, |ui| {
            if ui.button(tr!("Enregistrer le journal…", "Save log…")).clicked() {
                self.export(&job.log_text());
            }
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                close = primary(ui, true, tr!("Terminer", "Done")).clicked();
                if let Ok(r) = &result {
                    extras = more && ui.button(tr!("Applications et réseau…", "Apps and network…")).clicked();
                    if r.restart && ui.button(tr!("Redémarrer maintenant", "Restart now")).clicked() {
                        win::restart();
                    }
                    if let Some(path) = &r.path
                        && ui.button(tr!("Ouvrir l'emplacement", "Show in folder")).clicked()
                    {
                        show_in_explorer(path);
                    }
                }
            });
        });
        page(ui, |ui| {
            match &result {
                Ok(r) => {
                    let path = r.path.as_ref().map_or(String::new(), |p| p.display().to_string());
                    outcome(ui, '\u{E73E}', palette(ui).data, &r.title, &path);
                    if r.restart {
                        notice(ui, tr!("Redémarre l'ordinateur pour que tous les changements prennent effet.", "Restart the computer for all the changes to take effect."));
                    }
                    if r.warnings > 0 {
                        notice(ui, &trf!("{} à lire dans le journal ci-dessous.", "{} in the log below.", format::count(r.warnings as u64, tr!("avertissement", "warning"))));
                    }
                    card(ui, |ui| {
                        ui.spacing_mut().interact_size.y = 20.0;
                        r.facts.iter().for_each(|(name, value)| fact(ui, name, value));
                    });
                }
                Err(e) if e == cancelled_text() => outcome(ui, '\u{E711}', palette(ui).muted, tr!("Opération annulée", "Operation cancelled"), tr!("Aucun fichier n'a été laissé à moitié écrit.", "No file was left half-written.")),
                Err(e) => {
                    let safe = tr!("Rien n'a été effacé dans le profil de départ.", "Nothing was deleted from the original profile.");
                    let under = deleted.as_deref().unwrap_or(safe);
                    outcome(ui, '\u{E7BA}', palette(ui).warn, tr!("L'opération n'a pas abouti", "The operation failed"), under);
                    notice(ui, e);
                }
            }
            ui.add_space(8.0);
            section(ui, tr!("Journal", "Log"));
            log(ui, job);
        });
        if extras {
            self.page = Page::Extras;
        }
        if close || extras {
            self.running = None;
        }
    }

    fn export(&mut self, text: &str) {
        let name = trf!("journal-{}.txt", "log-{}.txt", format::file_date(std::time::SystemTime::now()));
        if let Some(path) = rfd::FileDialog::new().set_file_name(name).add_filter(tr!("Texte", "Text"), &["txt"]).save_file()
            && let Err(e) = std::fs::write(path, format!("\u{feff}{text}"))
        {
            self.dialog = Some(Dialog::Message(trf!("Le journal n'a pas pu être enregistré : {e}", "Couldn't save the log: {e}")));
        }
    }

    // ------------------------------------------------------------ dialogues

    fn dialogs(&mut self, ui: &mut Ui) {
        if let Some(job) = self.running.as_ref().map(|r| r.job.clone()) {
            let question = job.state().question.clone();
            if let Some((file, error)) = question {
                modal(ui, tr!("Fichier inaccessible", "File can't be accessed"), |ui| {
                    ui.add(Label::new(strong(&file)).wrap());
                    ui.add(Label::new(&error).wrap());
                    muted(ui, tr!("Ferme le programme qui l'utilise, puis réessaie.", "Close the program that's using it, then try again."));
                    ui.add_space(6.0);
                    ui.horizontal(|ui| {
                        let choices = [(tr!("Réessayer", "Try again"), Answer::Retry), (tr!("Ignorer", "Skip"), Answer::Ignore), (tr!("Toujours ignorer", "Always skip"), Answer::AlwaysIgnore), (tr!("Abandonner", "Stop"), Answer::Abort)];
                        for (name, answer) in choices {
                            let button = if answer == Answer::Retry { primary(ui, true, name) } else { ui.button(name) };
                            if button.clicked() {
                                job.answer(answer);
                            }
                        }
                    });
                });
                return;
            }
        }
        let Some(dialog) = self.dialog.take() else { return };
        let (heading, text, yes, no) = match &dialog {
            Dialog::Message(text) => (tr!("À savoir", "Notice"), text.clone(), tr!("Compris", "OK"), None),
            Dialog::Elevate(text) => (tr!("Droits administrateur", "Administrator rights"), text.clone(), restart_text(), Some(tr!("Annuler", "Cancel"))),
            Dialog::Cancel => (
                tr!("Arrêter l'opération ?", "Stop the operation?"),
                tr!("Une sauvegarde inachevée est effacée. Une archive en cours de mise à jour redevient comme avant. Pendant une restauration, les fichiers déjà copiés dans un dossier existant y restent. L'installation d'une application déjà commencée va jusqu'au bout.", "An unfinished backup is deleted. An archive being updated goes back to its previous state. If you stop a restore, files already copied to an existing folder stay there. An app that is already being installed will finish.").into(),
                tr!("Arrêter", "Stop"),
                Some(tr!("Continuer", "Keep going")),
            ),
            Dialog::Unassigned => (
                tr!("Profils sans compte", "Profiles without an account"),
                tr!("Ces dossiers ne sont reliés à aucun compte Windows : ils viennent souvent d'un ancien disque ou d'un compte supprimé. Vérifie que c'est bien le profil voulu avant de le sauvegarder.", "These folders aren't linked to any Windows account. They often come from an old drive or a deleted account. Check that it's the profile you want before backing it up.").into(),
                tr!("Les afficher", "Show them"),
                Some(tr!("Annuler", "Cancel")),
            ),
            Dialog::Replace(path) => (
                tr!("Remplacer l'archive ?", "Replace the archive?"),
                trf!("Une archive porte déjà ce nom : {}. Elle sera remplacée à la fin de la nouvelle sauvegarde.", "An archive with this name already exists: {}. It will be replaced when the new backup finishes.", path.display()),
                tr!("Remplacer", "Replace"),
                Some(tr!("Annuler", "Cancel")),
            ),
            Dialog::Merge(r) => (
                tr!("Compléter ce profil ?", "Add files to this profile?"),
                trf!(
                    "Les fichiers de l'archive vont rejoindre {}. {} Ceux qui sont remplacés ne pourront pas être récupérés ; « Simuler » en donne la liste.", "The files in the archive will be added to {}. {} Replaced files can't be recovered; “Preview” lists them.",
                    if let Mode::Merge(p) = &r.mode { p.display().to_string() } else { String::new() },
                    if r.overwrite { tr!("Tous les fichiers de même nom seront remplacés.", "All files with the same name will be replaced.") } else { tr!("Les fichiers de même nom plus anciens seront remplacés.", "Older files with the same name will be replaced.") }
                ),
                tr!("Compléter", "Add files"),
                Some(tr!("Annuler", "Cancel")),
            ),
            Dialog::Delete(p) => (
                tr!("Supprimer ce profil ?", "Delete this profile?"),
                trf!(
                    "{} et tout son contenu seront effacés pour toujours, sans passer par la corbeille : documents, images, bureau et réglages. Si tu veux les garder, fais d'abord une sauvegarde.\n\nLe compte Windows « {} » est supprimé aussi : il disparaît de l'écran de connexion. Seul un compte de domaine ou intégré à Windows reste.",
                    "{} and everything in it will be deleted permanently, without going to the Recycle Bin: documents, pictures, desktop and settings. If you want to keep them, make a backup first.\n\nThe Windows account “{}” is deleted too, and disappears from the sign-in screen. Only a domain account or one built into Windows stays.",
                    p.path.display(),
                    p.user
                ),
                tr!("Supprimer", "Delete"),
                Some(tr!("Annuler", "Cancel")),
            ),
        };
        let mut answer = None;
        let closed = modal(ui, heading, |ui| {
            ui.add(Label::new(&text).wrap());
            ui.add_space(6.0);
            ui.horizontal(|ui| {
                if primary(ui, true, yes).clicked() {
                    answer = Some(true);
                }
                if no.is_some_and(|no| ui.button(no).clicked()) {
                    answer = Some(false);
                }
            });
        });
        match (answer, dialog) {
            (None, dialog) if !closed => self.dialog = Some(dialog),
            (Some(true), Dialog::Cancel) => self.running.iter().for_each(|r| r.job.cancel()),
            (Some(true), Dialog::Elevate(_)) => self.elevate(ui.ctx()),
            (Some(true), Dialog::Unassigned) => self.backup.show_unassigned = true,
            (Some(true), Dialog::Replace(path)) => self.start_backup(path),
            (Some(true), Dialog::Merge(r)) => self.start_restore(*r),
            (Some(true), Dialog::Delete(p)) => self.start_delete(p),
            _ => {}
        }
    }
}

/// Titre de fin, avec une pastille qui dit d'un coup d'œil si tout va bien.
fn outcome(ui: &mut Ui, code: char, color: Color32, text: &str, under: &str) {
    ui.horizontal(|ui| {
        let (spot, _) = ui.allocate_exact_size(Vec2::splat(48.0), Sense::hover());
        tile(ui, spot.center(), 48.0, 24.0, color, icon(code, 22.0));
        ui.add_space(4.0);
        ui.vertical(|ui| {
            ui.spacing_mut().item_spacing.y = 2.0;
            ui.heading(text);
            ui.add(Label::new(RichText::new(under).color(palette(ui).muted)).truncate());
        });
    });
    ui.add_space(8.0);
}

/// Invite affichée tant qu'un fichier est tenu au-dessus de la fenêtre.
fn drop_hint(ui: &Ui) {
    let p = palette(ui);
    let painter = ui.ctx().layer_painter(LayerId::new(Order::Foreground, Id::unique("depot")));
    let area = ui.ctx().content_rect();
    painter.rect_filled(area, 0.0, p.background.gamma_multiply(0.96));
    painter.rect(area.shrink(18.0), 16.0, Color32::TRANSPARENT, Stroke::new(2.0, p.accent), StrokeKind::Inside);
    let text = tr!("Dépose l'archive, ou le dossier d'un profil", "Drop the archive or a profile folder");
    painter.text(area.center(), Align2::CENTER_CENTER, text, FontId::new(22.0, bold()), p.text);
}

/// Affiche un dialogue. Vrai si la personne l'a fermé avec Échap ou en cliquant à côté.
fn modal(ui: &mut Ui, heading: &str, add: impl FnOnce(&mut Ui)) -> bool {
    let p = palette(ui);
    let frame = Frame::new().fill(p.card).stroke(Stroke::new(1.0, p.line)).corner_radius(12).inner_margin(22);
    Modal::new(Id::unique("dialogue"))
        .frame(frame)
        .show(ui.ctx(), |ui| {
            ui.set_width(500.0);
            ui.label(strong(heading).size(19.0));
            add(ui);
        })
        .should_close()
}

fn log(ui: &mut Ui, job: &Job) {
    card(ui, |ui| {
        let state = job.state();
        let area = ScrollArea::vertical().auto_shrink(false).stick_to_bottom(true);
        area.show_rows(ui, 16.0, state.log.len(), |ui, rows| {
            let p = palette(ui);
            for (level, text) in &state.log[rows] {
                let color = if *level == Level::Warn { p.warn } else { p.muted };
                ui.add(Label::new(RichText::new(text).small().color(color)).truncate());
            }
        });
    });
}

impl eframe::App for App {
    fn logic(&mut self, ctx: &Context, _frame: &mut eframe::Frame) {
        set_dark(ctx, self.settings.dark);
        if self.poll() {
            ctx.request_repaint_after(Duration::from_millis(50));
        }
        // Une clé branchée entre-temps apparaît au retour dans la fenêtre.
        if self.loading.is_none() && ctx.input(|i| i.events.contains(&Event::WindowFocused(true))) {
            self.refresh_profiles();
        }
        let dropped = ctx.input(|i| i.raw.dropped_files.iter().next().map(|f| f.path().to_path_buf()));
        if let Some(path) = dropped.filter(|_| self.running.is_none()) {
            if path.is_dir() {
                self.page = Page::Backup;
                self.add_profile(&path);
            } else {
                if ![Page::Explorer, Page::Extras].contains(&self.page) {
                    self.page = Page::Restore;
                }
                self.open_archive(path);
            }
        }
        let busy = self.busy();
        let title = match &self.running {
            Some(r) if busy => trf!("{:.0} % — {}", "{:.0}% — {}", (r.job.progress() * 100.0).floor(), crate::APP),
            _ => crate::APP.into(),
        };
        if self.window_title != title {
            // La fin d'une longue tâche se signale dans la barre des tâches.
            if !busy && !self.window_title.is_empty() && !ctx.input(|i| i.focused) {
                ctx.send_viewport_cmd(ViewportCommand::RequestUserAttention(UserAttentionType::Informational));
            }
            ctx.send_viewport_cmd(ViewportCommand::Title(title.clone()));
            self.window_title = title;
        }
        if busy && ctx.input(|i| i.viewport().close_requested()) {
            ctx.send_viewport_cmd(ViewportCommand::CancelClose);
            if !self.running.as_ref().is_some_and(|r| r.deletes) {
                self.dialog = Some(Dialog::Cancel);
            }
        }
        if let Some(path) = &self.screenshot {
            // Attend aussi la fin d'une analyse ou d'une ouverture, sans dépasser une minute.
            if self.frames < 119 || self.frames > 3600 || !(self.backup.poll() || self.loading.is_some() || self.opened.pending.is_some()) {
                self.frames += 1;
            }
            if self.frames == 120 {
                let path = path.clone();
                ctx.request_screenshot(move |shot: Arc<ColorImage>| {
                    let [w, h] = shot.resolution();
                    let _ = path.parent().map(std::fs::create_dir_all);
                    let saved = image::save_buffer(&path, shot.as_raw(), w as u32, h as u32, image::ColorType::Rgba8);
                    std::process::exit(saved.is_err() as i32);
                });
            }
            ctx.request_repaint();
        }
    }

    fn ui(&mut self, ui: &mut Ui, frame: &mut eframe::Frame) {
        self.sidebar(ui);
        if !self.admin {
            self.admin_banner(ui);
        }
        let now = ui.input(|i| i.time);
        if (self.view.0, self.view.1) != (self.page, self.running.is_some()) {
            self.view = (self.page, self.running.is_some(), now);
        }
        let shown = ((now - self.view.2) / 0.16).min(1.0) as f32;
        if shown < 1.0 {
            ui.set_opacity(shown);
            ui.ctx().request_repaint();
        }
        if self.running.is_some() {
            self.running_page(ui);
        } else {
            match self.page {
                Page::Home => self.home_page(ui),
                Page::Backup => self.backup_page(ui, frame),
                Page::Restore => self.restore_page(ui, frame),
                Page::Explorer => self.explorer_page(ui, frame),
                Page::Extras => self.extras_page(ui, frame),
                Page::History => self.history_page(ui),
                Page::Settings => self.settings_page(ui, frame),
            }
        }
        self.dialogs(ui);
        if self.running.is_none() && ui.input(|i| !i.raw.hovered_files.is_empty()) {
            drop_hint(ui);
        }
    }

    /// Couleur sous les pages, visible pendant leur fondu.
    fn clear_color(&self, visuals: &Visuals) -> [f32; 4] {
        visuals.panel_fill.to_normalized_gamma_f32()
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use egui_kittest::{Harness, kittest::Queryable};

    /// Avance l'interface jusqu'à ce que ce texte apparaisse.
    fn wait_for(h: &mut Harness<App>, text: &str) {
        for _ in 0..600 {
            h.step();
            if h.query_all_by_label(text).next().is_some() {
                return;
            }
            std::thread::sleep(Duration::from_millis(10));
        }
        panic!("« {text} » n'est jamais apparu");
    }

    fn click(h: &mut Harness<App>, text: &str) {
        h.get_all_by_label(text).last().unwrap().click();
        h.step();
        h.step();
    }

    #[test]
    fn locked_actions_say_why_and_do_nothing() {
        let dir = win::TempFolder::new("essai-verrous").unwrap();
        let source = dir.0.join("Zoé");
        std::fs::create_dir_all(&source).unwrap();
        std::fs::write(source.join("NTUSER.DAT"), "registre").unwrap();
        let args = Args { page: Some("sauvegarder".into()), profile: Some(source.clone()), ..Default::default() };
        let mut h = Harness::builder().with_size(vec2(1160.0, 1100.0)).build_eframe(|cc| App::new(cc, args));
        wait_for(&mut h, "Contenu");
        while h.state().loading.is_some() {
            h.step();
        }
        let zoe = h.state().profiles.iter().find(|p| p.user == "Zoé").unwrap().clone();
        let archive = dir.0.join("zoe.trans.zip");
        let b = crate::tasks::Backup { profile: zoe.clone(), settings: Settings::default(), excluded: vec![], dest: archive.clone(), password: None, update: false };
        crate::tasks::backup(&b, &Job::new()).unwrap();

        // Le profil d'un autre compte, d'abord sans puis avec les droits administrateur.
        h.state_mut().profiles = vec![Profile { sid: Some("S-1-5-21-0-0-0-0".into()), assigned: true, ..zoe }];
        for admin in [false, true] {
            h.state_mut().admin = admin;
            click(&mut h, "Sauvegarder");
            let shown = |h: &Harness<App>, text: &str| h.query_all_by_label(text).next().is_some();
            assert_eq!(shown(&h, "Mode limité : sans droits administrateur"), !admin);
            assert_eq!(shown(&h, "Nécessite les droits administrateur."), !admin);
            assert_eq!(shown(&h, "Contenu"), admin, "un profil illisible n'est pas présenté comme vide");
            click(&mut h, "Supprimer ce profil…");
            assert_eq!(shown(&h, "Supprimer ce profil ?"), admin);
            h.state_mut().dialog = None;

            h.state_mut().open_archive(archive.clone());
            click(&mut h, "Restaurer");
            wait_for(&mut h, "Créer le profil Windows");
            click(&mut h, "Créer le profil Windows");
            assert_eq!(shown(&h, "Créer un profil Windows nécessite les droits administrateur."), !admin);
            assert_eq!(shown(&h, "Compte de destination"), admin);
            assert!(h.state().running.is_none() && h.state().dialog.is_none());
        }
    }

    #[test]
    fn backup_then_browse_and_extract_by_clicking() {
        let dir = std::env::temp_dir().join(format!("ow-clics-{}", std::process::id()));
        let source = dir.join("Zoé");
        std::fs::create_dir_all(source.join("Documents")).unwrap();
        std::fs::create_dir_all(source.join("Music")).unwrap();
        std::fs::write(source.join("NTUSER.DAT"), "registre").unwrap();
        std::fs::write(source.join(r"Documents\lettre.txt"), "bonjour").unwrap();
        std::fs::write(source.join(r"Documents\autre.txt"), "autre").unwrap();
        std::fs::write(source.join(r"Music\air.mp3"), "la la la").unwrap();

        let args = Args { page: Some("sauvegarder".into()), profile: Some(source.clone()), ..Default::default() };
        let mut h = Harness::builder().with_size(vec2(1120.0, 1100.0)).build_eframe(|cc| App::new(cc, args));
        wait_for(&mut h, "Contenu");
        h.get_by_role_and_label(Role::CheckBox, "Musique").click();
        h.step();
        h.step();
        let archive = dir.join("zoe.trans.zip");
        h.state_mut().start_backup(archive.clone());
        wait_for(&mut h, "Profil sauvegardé");
        click(&mut h, "Terminer");
        assert!(h.state().settings.history[0].ok);

        click(&mut h, "Explorer une archive");
        h.state_mut().open_archive(archive);
        wait_for(&mut h, "NTUSER.DAT");
        assert!(h.query_all_by_label("Music").next().is_none(), "le dossier décoché n'est pas dans l'archive");
        click(&mut h, "Documents");
        wait_for(&mut h, "lettre.txt");
        h.get_all_by_role_and_label(Role::CheckBox, "lettre.txt").next().unwrap().click();
        h.step();
        h.step();
        assert_eq!(h.state().explorer.count(), 1);

        click(&mut h, "Restaurer");
        click(&mut h, "Extraire dans un dossier");
        click(&mut h, "Extraire");
        wait_for(&mut h, "Choisis le dossier de destination.");
        click(&mut h, "Compris");
        let out = dir.join("sortie");
        h.state_mut().restore.set_destination(out.clone());
        click(&mut h, "Simuler");
        wait_for(&mut h, "Simulation : rien n'a été écrit");
        assert!(!out.exists());
        click(&mut h, "Extraire");
        wait_for(&mut h, "Fichiers extraits");
        assert_eq!(std::fs::read_to_string(out.join(r"Documents\lettre.txt")).unwrap(), "bonjour");

        // Suppression : un identifiant inventé, que Windows ne connaît pas. Rien ne peut être effacé.
        click(&mut h, "Terminer");
        click(&mut h, "Sauvegarder");
        let mut fake = Profile { sid: Some("S-1-5-21-0-0-0-0".into()), assigned: true, loaded: true, ..h.state().profiles.iter().find(|p| p.user == "Zoé").unwrap().clone() };
        for loaded in [true, false] {
            fake.loaded = loaded;
            (h.state_mut().admin, h.state_mut().profiles) = (true, vec![fake.clone()]);
            h.step();
            click(&mut h, "Supprimer ce profil…");
            assert_eq!(h.query_by_label("Supprimer ce profil ?").is_some(), !loaded, "session ouverte : {loaded}");
        }
        click(&mut h, "Annuler");
        assert!(h.state().running.is_none() && source.exists());
        click(&mut h, "Supprimer ce profil…");
        click(&mut h, "Supprimer");
        wait_for(&mut h, "L'opération n'a pas abouti");
        assert!(source.exists() && h.state().backup.chosen.is_none());
        click(&mut h, "Terminer");

        for (page, _, name, _) in pages() {
            click(&mut h, name);
            assert!(h.state().page == page);
        }
        // Les réglages sont affichés en dernier ; le choix y change tous les écrans.
        click(&mut h, "English");
        assert_eq!(pages().map(|p| p.2), ["Home", "Back up", "Restore", "Browse an archive", "Apps and network", "History", "Settings"]);
        for (page, _, name, _) in pages() {
            click(&mut h, name);
            assert!(h.state().page == page);
        }
        assert!(h.state().settings.language == Some(Lang::English));
        click(&mut h, "Français");
        click(&mut h, "Accueil");
        std::fs::remove_dir_all(dir).unwrap();
        std::fs::remove_dir_all(std::env::temp_dir().join(crate::APP)).unwrap();
    }
}

fn window_icon() -> IconData {
    eframe::icon_data::from_png_bytes(include_bytes!("../../assets/openwizz.png")).unwrap_or_default()
}

pub fn run(args: Args) -> eframe::Result {
    let mut viewport = ViewportBuilder::default()
        .with_title(crate::APP)
        .with_inner_size(if args.demo.as_ref().is_some_and(|d| d.contains("petit")) { [940.0, 620.0] } else { [1160.0, 780.0] })
        .with_min_inner_size([940.0, 620.0])
        .with_icon(window_icon());
    if args.screenshot.is_some() {
        viewport = viewport.with_active(false).with_window_level(WindowLevel::AlwaysOnBottom);
    }
    let options = eframe::NativeOptions { viewport, centered: true, persist_window: false, ..Default::default() };
    eframe::run_native(crate::APP, options, Box::new(|cc| Ok(Box::new(App::new(cc, args)))))
}
