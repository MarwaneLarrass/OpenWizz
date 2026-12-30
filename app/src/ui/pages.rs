//! Écrans simples : accueil, historique et réglages.

use super::*;
use crate::settings::parse_types;

impl App {
    pub fn home_page(&mut self, ui: &mut Ui) {
        page(ui, |ui| {
            title(ui, "Que veux-tu faire ?", "Emporte un profil Windows d'un ordinateur à l'autre : fichiers, bureau, réglages et fond d'écran.");
            ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                let p = palette(ui);
                ui.columns(2, |c| {
                    let backup = "Rassemble un profil dans une archive, sur un disque externe, une clé ou le réseau.";
                    if action(&mut c[0], '\u{E74E}', p.accent, "Sauvegarder un profil", backup).clicked() {
                        self.page = Page::Backup;
                    }
                    let restore = "Remet en place une archive sur cet ordinateur, en entier ou en partie.";
                    if action(&mut c[1], '\u{E777}', p.data, "Restaurer un profil", restore).clicked() {
                        self.page = Page::Restore;
                    }
                });
                ui.add_space(4.0);
                let height = 32.0 + (self.drives.len() as f32 * 44.0).max(4.0 * 30.0);
                ui.columns(2, |c| {
                    card(&mut c[0], |ui| {
                        ui.set_min_height(height);
                        section(ui, "Disques");
                        self.drives.iter().for_each(|d| drive(ui, d));
                    });
                    card(&mut c[1], |ui| {
                        ui.set_min_height(height);
                        section(ui, "Cet ordinateur");
                        ui.spacing_mut().interact_size.y = 22.0;
                        fact(ui, "Nom", &win::computer_name());
                        fact(ui, "Windows", &self.windows);
                        let accounts = self.profiles.iter().filter(|p| p.assigned).count();
                        fact(ui, "Profils", &if self.profiles.is_empty() && self.loading.is_some() { "…".into() } else { accounts.to_string() });
                        fact(ui, "Droits", if self.admin { "administrateur" } else { "limités à ton compte" });
                    });
                });
                ui.add_space(4.0);
                card(ui, |ui| {
                    section(ui, "Dernières opérations");
                    if self.settings.history.is_empty() {
                        muted(ui, "Rien pour l'instant. Tes sauvegardes et tes restaurations s'afficheront ici.");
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
            title(ui, "Historique", "Les 100 dernières opérations, avec leur journal complet.");
            if self.settings.history.is_empty() {
                card(ui, |ui| muted(ui, "Rien pour l'instant."));
            }
            ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                for (i, h) in self.settings.history.iter().enumerate() {
                    card(ui, |ui| {
                        ui.horizontal(|ui| history_line(ui, h));
                        ui.push_id(i, |ui| {
                            CollapsingHeader::new("Journal").show(ui, |ui| {
                                ui.add(Label::new(RichText::new(&h.log).small()).wrap());
                                ui.horizontal(|ui| {
                                    if ui.button("Enregistrer le journal…").clicked() {
                                        save = Some(h.log.clone());
                                    }
                                    if let Some(path) = h.path.as_ref().filter(|p| p.exists())
                                        && ui.button("Ouvrir l'emplacement").clicked()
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
            title(ui, "Réglages", "Ils s'appliquent à toutes les prochaines sauvegardes.");
            ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                card(ui, |ui| {
                    section(ui, "Dossiers en plus");
                    muted(ui, "Des dossiers hors du profil à emporter aussi. Ajoute \\*.pdf*.docx à la fin pour ne garder que certains types.");
                    changed |= list_editor(ui, &mut self.settings.include, || rfd::FileDialog::new().set_parent(frame).pick_folder());
                });
                card(ui, |ui| {
                    section(ui, "Dossiers à laisser de côté");
                    muted(ui, "Chemins à l'intérieur du profil, par exemple Pictures ou Documents\\Archives.");
                    let base = self.backup.chosen.clone();
                    let mut outside = false;
                    changed |= list_editor(ui, &mut self.settings.exclude_folders, || {
                        let picked = rfd::FileDialog::new().set_parent(frame).set_directory(base.clone().unwrap_or_default()).pick_folder()?;
                        let inside = self.profiles.iter().find_map(|p| picked.strip_prefix(&p.path).ok()).filter(|p| !p.as_os_str().is_empty());
                        outside = inside.is_none();
                        inside.map(Path::to_path_buf)
                    });
                    if outside {
                        self.dialog = Some(Dialog::Message("Choisis un dossier situé à l'intérieur d'un profil.".into()));
                    }
                });
                card(ui, |ui| {
                    section(ui, "Types de fichiers à laisser de côté");
                    muted(ui, "Écris leurs extensions, par exemple : mp3 iso");
                    let r = field(ui, "Extensions", &mut self.types_text, false);
                    if r.lost_focus() {
                        self.settings.exclude_types = parse_types(&self.types_text);
                        self.types_text = self.settings.exclude_types.join(" ");
                        changed = true;
                    }
                });
                card(ui, |ui| {
                    section(ui, "Ancienne application");
                    muted(ui, "Reprend les dossiers, les types et les options d'un fichier Transwiz.config.");
                    if ui.button("Importer un fichier .config…").clicked()
                        && let Some(path) = rfd::FileDialog::new().set_parent(frame).add_filter("Réglages", &["config", "xml"]).pick_file()
                    {
                        let text = std::fs::read(path).map(|b| crate::archive::decode(&b)).map_err(|e| e.to_string());
                        let done = text.and_then(|t| self.settings.import(&t));
                        self.types_text = self.settings.exclude_types.join(" ");
                        changed = done.is_ok();
                        self.dialog = Some(Dialog::Message(done.map_or_else(|e| e, |_| "Réglages importés.".into())));
                    }
                });
                muted(ui, format!("{} {}", crate::APP, env!("CARGO_PKG_VERSION")));
            });
        });
        if changed {
            self.save_settings();
            self.backup.analyse(&self.settings);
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
            muted(ui, format!("{} libres sur {}", format::size(d.free), format::size(d.total)));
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
            if icon_button(ui, '\u{E74D}', "Retirer").clicked() {
                remove = Some(i);
            }
        });
    }
    if let Some(i) = remove {
        list.remove(i);
        changed = true;
    }
    if ui.button("Ajouter un dossier…").clicked()
        && let Some(path) = pick()
    {
        list.push(path.to_string_lossy().into());
        changed = true;
    }
    changed
}
