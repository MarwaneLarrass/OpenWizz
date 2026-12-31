//! Écrans simples : accueil, historique et réglages.

use super::*;
use crate::settings::parse_types;

impl App {
    pub fn home_page(&mut self, ui: &mut Ui) {
        page(ui, |ui| {
            title(ui, tr!("Que veux-tu faire ?", "What would you like to do?"), tr!("Emporte un profil Windows d'un ordinateur à l'autre : fichiers, bureau, réglages et fond d'écran.", "Move a Windows profile from one computer to another: files, desktop, settings and wallpaper."));
            ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                let p = palette(ui);
                ui.columns(2, |c| {
                    let backup = tr!("Rassemble un profil dans une archive, sur un disque externe, une clé ou le réseau.", "Pack a profile into one archive, on an external drive, a USB stick or the network.");
                    if action(&mut c[0], '\u{E74E}', p.accent, tr!("Sauvegarder un profil", "Back up a profile"), backup).clicked() {
                        self.page = Page::Backup;
                    }
                    let restore = tr!("Remet en place une archive sur cet ordinateur, en entier ou en partie.", "Put an archive back on this computer, in full or in part.");
                    if action(&mut c[1], '\u{E777}', p.data, tr!("Restaurer un profil", "Restore a profile"), restore).clicked() {
                        self.page = Page::Restore;
                    }
                });
                ui.add_space(4.0);
                let height = 32.0 + (self.drives.len() as f32 * 44.0).max(4.0 * 30.0);
                ui.columns(2, |c| {
                    card(&mut c[0], |ui| {
                        ui.set_min_height(height);
                        section(ui, tr!("Disques", "Drives"));
                        self.drives.iter().for_each(|d| drive(ui, d));
                    });
                    card(&mut c[1], |ui| {
                        ui.set_min_height(height);
                        section(ui, tr!("Cet ordinateur", "This computer"));
                        ui.spacing_mut().interact_size.y = 22.0;
                        fact(ui, tr!("Nom", "Name"), &win::computer_name());
                        fact(ui, "Windows", &self.windows);
                        let accounts = self.profiles.iter().filter(|p| p.assigned).count();
                        fact(ui, tr!("Profils", "Profiles"), &if self.profiles.is_empty() && self.loading.is_some() { "…".into() } else { accounts.to_string() });
                        fact(ui, tr!("Droits", "Rights"), if self.admin { tr!("administrateur", "administrator") } else { tr!("limités à ton compte", "limited to your account") });
                    });
                });
                ui.add_space(4.0);
                card(ui, |ui| {
                    section(ui, tr!("Dernières opérations", "Recent activity"));
                    if self.settings.history.is_empty() {
                        muted(ui, tr!("Rien pour l'instant. Tes sauvegardes et tes restaurations s'afficheront ici.", "Nothing yet. Your backups and restores will appear here."));
                    }
                    for h in self.settings.history.iter().take(5) {
                        ui.horizontal(|ui| history_line(ui, h));
                    }
                });
            });
        });
    }

    pub fn history_page(&mut self, ui: &mut Ui) {
        let mut save = None;
        page(ui, |ui| {
            title(ui, tr!("Historique", "History"), tr!("Les 100 dernières opérations, avec leur journal complet.", "Your last 100 operations, with their full logs."));
            if self.settings.history.is_empty() {
                card(ui, |ui| muted(ui, tr!("Rien pour l'instant.", "Nothing yet.")));
            }
            ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                for (i, h) in self.settings.history.iter().enumerate() {
                    card(ui, |ui| {
                        ui.horizontal(|ui| history_line(ui, h));
                        ui.push_id(i, |ui| {
                            CollapsingHeader::new(tr!("Journal", "Log")).show(ui, |ui| {
                                ui.add(Label::new(RichText::new(&h.log).small()).wrap());
                                ui.horizontal(|ui| {
                                    if ui.button(tr!("Enregistrer le journal…", "Save log…")).clicked() {
                                        save = Some(h.log.clone());
                                    }
                                    if let Some(path) = h.path.as_ref().filter(|p| p.exists())
                                        && ui.button(tr!("Ouvrir l'emplacement", "Show in folder")).clicked()
                                    {
                                        show_in_explorer(path);
                                    }
                                });
                            });
                        });
                    });
                }
            });
        });
        if let Some(text) = save {
            self.export(&text);
        }
    }

    pub fn settings_page(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        let mut changed = false;
        page(ui, |ui| {
            title(ui, tr!("Réglages", "Settings"), tr!("Ils s'appliquent à toutes les prochaines sauvegardes.", "These apply to all future backups."));
            ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                card(ui, |ui| {
                    // Dans les deux langues : ce titre doit se lire même si l'autre est affichée.
                    section(ui, "Langue / Language");
                    ui.horizontal(|ui| {
                        for (value, name) in Lang::ALL {
                            if ui.selectable_label(lang::english() == (value == Lang::English), name).clicked() {
                                lang::set(value);
                                self.settings.language = Some(value);
                                self.restore.plan = None;
                                self.explorer.relabel();
                                self.save_settings();
                            }
                        }
                    });
                });
                card(ui, |ui| {
                    section(ui, tr!("Dossiers en plus", "Extra folders"));
                    muted(ui, tr!("Des dossiers hors du profil à emporter aussi. Ajoute \\*.pdf*.docx à la fin pour ne garder que certains types.", "Folders outside the profile to include too. Add \\*.pdf*.docx at the end to keep only certain file types."));
                    changed |= list_editor(ui, &mut self.settings.include, || rfd::FileDialog::new().set_parent(frame).pick_folder());
                });
                card(ui, |ui| {
                    section(ui, tr!("Dossiers à laisser de côté", "Folders to leave out"));
                    muted(ui, tr!("Chemins à l'intérieur du profil, par exemple Pictures ou Documents\\Archives.", "Paths inside the profile, such as Pictures or Documents\\Archives."));
                    let base = self.backup.chosen.clone();
                    let mut outside = false;
                    changed |= list_editor(ui, &mut self.settings.exclude_folders, || {
                        let picked = rfd::FileDialog::new().set_parent(frame).set_directory(base.clone().unwrap_or_default()).pick_folder()?;
                        let inside = self.profiles.iter().find_map(|p| picked.strip_prefix(&p.path).ok()).filter(|p| !p.as_os_str().is_empty());
                        outside = inside.is_none();
                        inside.map(Path::to_path_buf)
                    });
                    if outside {
                        self.dialog = Some(Dialog::Message(tr!("Choisis un dossier situé à l'intérieur d'un profil.", "Choose a folder inside a profile.").into()));
                    }
                });
                card(ui, |ui| {
                    section(ui, tr!("Types de fichiers à laisser de côté", "File types to leave out"));
                    muted(ui, tr!("Écris leurs extensions, par exemple : mp3 iso", "Enter their extensions, for example: mp3 iso"));
                    let r = field(ui, "Extensions", &mut self.types_text, false);
                    if r.lost_focus() {
                        self.settings.exclude_types = parse_types(&self.types_text);
                        self.types_text = self.settings.exclude_types.join(" ");
                        changed = true;
                    }
                });
                card(ui, |ui| {
                    section(ui, tr!("Ancienne application", "Previous app"));
                    muted(ui, tr!("Reprend les dossiers, les types et les options d'un fichier Transwiz.config.", "Import the folders, file types and options from a Transwiz.config file."));
                    if ui.button(tr!("Importer un fichier .config…", "Import a .config file…")).clicked()
                        && let Some(path) = rfd::FileDialog::new().set_parent(frame).add_filter(tr!("Réglages", "Settings"), &["config", "xml"]).pick_file()
                    {
                        let text = std::fs::read(path).map(|b| crate::archive::decode(&b)).map_err(|e| e.to_string());
                        let done = text.and_then(|t| self.settings.import(&t));
                        self.types_text = self.settings.exclude_types.join(" ");
                        changed = done.is_ok();
                        self.dialog = Some(Dialog::Message(done.map_or_else(|e| e, |_| tr!("Réglages importés.", "Settings imported.").into())));
                    }
                });
                card(ui, |ui| self.updates(ui));
            });
        });
        if changed {
            self.save_settings();
            self.backup.analyse(&self.settings);
        }
    }
}

impl App {
    fn updates(&mut self, ui: &mut Ui) {
        section(ui, tr!("Mises à jour", "Updates"));
        muted(ui, trf!("Version installée : {}", "Installed version: {}", updater::VERSION));
        ui.horizontal(|ui| {
            let free = self.update_pending.is_none();
            if ui.add_enabled(free, Button::new(tr!("Vérifier les mises à jour", "Check for updates"))).clicked() {
                self.update = None;
                self.update_pending = Some(background(updater::check));
            }
            if ui.button(tr!("Voir les versions sur GitHub", "See releases on GitHub")).clicked() {
                open_page(updater::RELEASES);
            }
        });
        match &self.update {
            Some(updater::Status::Planned) => _ = muted(ui, tr!("La vérification automatique arrivera dans une prochaine version. En attendant, compare ta version à la plus récente sur GitHub.", "Automatic checking is coming in a future version. Until then, compare your version with the latest one on GitHub.")),
            Some(updater::Status::Current) => _ = muted(ui, tr!("Tu as la version la plus récente.", "You have the latest version.")),
            Some(updater::Status::Newer(version)) => notice(ui, &trf!("La version {version} est disponible.", "Version {version} is available.")),
            None => {}
        }
    }
}

fn drive(ui: &mut Ui, d: &win::Drive) {
    let p = palette(ui);
    ui.spacing_mut().interact_size.y = 22.0;
    ui.spacing_mut().item_spacing.y = 4.0;
    ui.add_space(4.0);
    ui.horizontal(|ui| {
        ui.label(icon('\u{EDA2}', 15.0).color(p.muted));
        ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
            muted(ui, trf!("{} libres sur {}", "{} free of {}", format::size(d.free), format::size(d.total)));
            if d.fat32 {
                badge(ui, "FAT32");
            }
            ui.with_layout(Layout::left_to_right(Align::Center), |ui| {
                ui.add(Label::new(strong(format!("{} {}", d.root.trim_end_matches('\\'), d.label))).truncate());
            });
        });
    });
    let full = d.free < d.total / 10;
    bar(ui, 1.0 - d.free as f32 / d.total.max(1) as f32, vec2(ui.available_width(), 7.0), if full { p.warn } else { p.data });
}

fn history_line(ui: &mut Ui, h: &HistoryEntry) {
    let p = palette(ui);
    let (code, color) = if h.ok { ('\u{E73E}', p.data) } else { ('\u{E711}', p.warn) };
    ui.label(icon(code, 14.0).color(color));
    ui.label(strong(&h.action));
    ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
        muted(ui, format!("{}, {}", format::date(format::from_unix(h.when)), format::duration(h.seconds)));
        ui.with_layout(Layout::left_to_right(Align::Center), |ui| ui.add(Label::new(&h.detail).truncate()).on_hover_text(&h.detail));
    });
}

/// Liste modifiable, avec un bouton qui ouvre le choix d'un dossier. Vrai si elle a changé.
fn list_editor(ui: &mut Ui, list: &mut Vec<String>, pick: impl FnOnce() -> Option<PathBuf>) -> bool {
    let mut changed = false;
    let mut remove = None;
    for (i, text) in list.iter_mut().enumerate() {
        ui.horizontal(|ui| {
            changed |= ui.add(TextEdit::singleline(text).desired_width(ui.available_width() - 60.0).margin(Margin::symmetric(10, 7))).lost_focus();
            if icon_button(ui, '\u{E74D}', tr!("Retirer", "Remove")).clicked() {
                remove = Some(i);
            }
        });
    }
    if let Some(i) = remove {
        list.remove(i);
        changed = true;
    }
    if ui.button(tr!("Ajouter un dossier…", "Add a folder…")).clicked()
        && let Some(path) = pick()
    {
        list.push(path.to_string_lossy().into());
        changed = true;
    }
    changed
}
