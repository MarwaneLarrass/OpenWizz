//! Écran « Explorer » : parcourir une archive, chercher et sortir quelques fichiers.

use super::*;
use crate::archive::{Item, Place};
use std::borrow::Cow;
use std::collections::HashMap;
use std::time::SystemTime;

#[derive(Default)]
pub struct State {
    folder: String,
    query: String,
    /// Un oui ou un non par élément de l'archive, et le total de ce qui est coché.
    selected: Vec<bool>,
    picked: usize,
    files: u64,
    bytes: u64,
    /// Lignes affichées, et pour quels dossier et recherche elles ont été demandées.
    rows: Vec<Row>,
    wanted: Option<(String, String)>,
    pending: Option<Receiver<Vec<Row>>>,
}

struct Row {
    name: String,
    /// Chemin complet dans l'archive, seulement pour un dossier.
    folder: Option<String>,
    items: Vec<usize>,
    picked: usize,
    files: u64,
    size: u64,
    modified: SystemTime,
}

impl State {
    pub fn new(archive: &Archive) -> Self {
        Self { selected: vec![false; archive.items.len()], ..Default::default() }
    }

    #[cfg(test)]
    pub fn count(&self) -> usize {
        self.picked
    }

    /// Prépare les lignes à part : une archive peut contenir des centaines de milliers de fichiers.
    fn refresh(&mut self, items: &Arc<Vec<Item>>) {
        let wanted = (self.folder.clone(), self.query.clone());
        if self.wanted.as_ref() != Some(&wanted) {
            let items = items.clone();
            self.wanted = Some(wanted.clone());
            self.pending = Some(background(move || build(&items, &wanted.0, &wanted.1)));
        }
        // Un dossier ordinaire arrive avant l'image suivante, sans clignotement.
        if let Some(mut rows) = self.pending.as_ref().and_then(|rx| rx.recv_timeout(Duration::from_millis(8)).ok()) {
            rows.iter_mut().for_each(|r| r.picked = r.items.iter().filter(|i| self.selected[**i]).count());
            self.rows = rows;
            self.pending = None;
        }
    }

    fn set(&mut self, items: &[Item], row: usize, on: bool) {
        let row = &mut self.rows[row];
        for &i in &row.items {
            if self.selected[i] == on {
                continue;
            }
            self.selected[i] = on;
            let (files, bytes) = (!items[i].dir as u64, items[i].size);
            if on {
                (self.picked, self.files, self.bytes) = (self.picked + 1, self.files + files, self.bytes + bytes);
            } else {
                (self.picked, self.files, self.bytes) = (self.picked - 1, self.files - files, self.bytes - bytes);
            }
        }
        row.picked = if on { row.items.len() } else { 0 };
    }

    /// Les dossiers de service changent de nom avec la langue : retour à la racine, sans rien décocher.
    pub fn relabel(&mut self) {
        self.folder.clear();
        self.wanted = None;
    }

    fn clear(&mut self) {
        self.selected.fill(false);
        self.rows.iter_mut().for_each(|r| r.picked = 0);
        (self.picked, self.files, self.bytes) = (0, 0, 0);
    }
}

/// Chemin montré à la personne, qui diffère des noms de service de l'archive.
fn shown(item: &Item) -> Option<Cow<'_, str>> {
    match &item.place {
        Place::Profile(p) => Some(p.into()),
        Place::Extra(_, p) => Some(trf!("Dossiers en plus\\{p}", "Extra folders\\{p}").into()),
        Place::Wallpaper(p) => Some(trf!("Fond d'écran\\{p}", "Wallpaper\\{p}").into()),
        Place::Internal => None,
    }
}

fn build(items: &[Item], folder: &str, query: &str) -> Vec<Row> {
    let query = query.to_lowercase();
    let prefix = if folder.is_empty() { String::new() } else { format!("{folder}\\") };
    let mut rows: Vec<Row> = vec![];
    let mut dirs: HashMap<String, usize> = HashMap::new();
    for item in items {
        let Some(path) = shown(item) else { continue };
        let Some(rest) = path.strip_prefix(&prefix).filter(|r| !r.is_empty()) else { continue };
        let single = |name: &str| Row {
            name: name.into(),
            folder: None,
            items: vec![item.index],
            picked: 0,
            files: 1,
            size: item.size,
            modified: item.modified,
        };
        if !query.is_empty() {
            if !item.dir && rest.to_lowercase().contains(&query) {
                rows.push(single(rest));
            }
            continue;
        }
        let top = match rest.split_once('\\') {
            Some((top, _)) => top,
            None if item.dir => rest,
            None => {
                rows.push(single(rest));
                continue;
            }
        };
        let at = match dirs.get(top) {
            Some(at) => *at,
            None => {
                let folder = Some(format!("{prefix}{top}"));
                rows.push(Row { name: top.into(), folder, items: vec![], picked: 0, files: 0, size: 0, modified: SystemTime::UNIX_EPOCH });
                dirs.insert(top.into(), rows.len() - 1);
                rows.len() - 1
            }
        };
        let row = &mut rows[at];
        row.items.push(item.index);
        row.size += item.size;
        if !item.dir {
            row.files += 1;
            row.modified = row.modified.max(item.modified);
        }
    }
    rows.sort_by_cached_key(|r| (r.folder.is_none(), r.name.to_lowercase()));
    rows
}

impl App {
    pub fn explorer_page(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        if self.opened.archive.is_none() {
            return page(ui, |ui| {
                title(ui, tr!("Explorer une archive", "Browse an archive"), tr!("Retrouve un fichier précis et sors-le sans tout restaurer.", "Find a specific file and extract it without restoring everything."));
                self.archive_card(ui, frame);
            });
        }
        self.explorer_footer(ui, frame);
        page(ui, |ui| {
            let Some(archive) = &self.opened.archive else { return };
            let s = &mut self.explorer;
            let mut change = false;
            ui.horizontal(|ui| {
                ui.heading(tr!("Explorer une archive", "Browse an archive"));
                ui.with_layout(Layout::right_to_left(Align::Center), |ui| change = ui.button(tr!("Changer d'archive…", "Change archive…")).clicked());
            });
            ui.add_space(4.0);
            ui.horizontal(|ui| {
                let hint = tr!("Chercher dans ce dossier et ses sous-dossiers", "Search this folder and its subfolders");
                ui.label(icon('\u{E721}', 16.0).color(palette(ui).muted));
                let edit = TextEdit::singleline(&mut s.query).hint_text(hint).desired_width(ui.available_width() - 48.0).margin(Margin::symmetric(10, 7));
                ui.add(edit);
                if !s.query.is_empty() && icon_button(ui, '\u{E894}', tr!("Effacer la recherche", "Clear search")).clicked() {
                    s.query.clear();
                }
            });
            ui.horizontal_wrapped(|ui| {
                if ui.link(&archive.manifest.user).clicked() {
                    s.folder.clear();
                }
                let parts: Vec<String> = s.folder.split('\\').filter(|p| !p.is_empty()).map(Into::into).collect();
                for (i, part) in parts.iter().enumerate() {
                    muted(ui, "›");
                    if ui.link(part).clicked() {
                        s.folder = parts[..=i].join("\\");
                    }
                }
            });
            s.refresh(&archive.items);
            let (mut enter, mut toggle) = (None, None);
            card(ui, |ui| {
                if s.rows.is_empty() {
                    match () {
                        _ if s.pending.is_some() => _ = ui.spinner(),
                        _ if s.query.is_empty() => _ = muted(ui, tr!("Ce dossier est vide.", "This folder is empty.")),
                        _ => _ = muted(ui, tr!("Aucun fichier ne correspond.", "No matching files.")),
                    }
                }
                ui.spacing_mut().item_spacing.y = 2.0;
                ScrollArea::vertical().auto_shrink(false).show_rows(ui, ROW, s.rows.len(), |ui, range| {
                    for i in range {
                        row_ui(ui, i, &s.rows[i], &mut toggle, &mut enter);
                    }
                });
            });
            if let Some((row, on)) = toggle {
                s.set(&archive.items, row, on);
            }
            if let Some(folder) = enter {
                s.folder = folder;
            }
            if s.pending.is_some() {
                ui.ctx().request_repaint();
            }
            if change {
                self.choose_archive(frame);
            }
        });
    }

    fn explorer_footer(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        let any = self.explorer.picked > 0;
        footer(ui, |ui| {
            if any {
                ui.label(strong(format!("{}, {}", format::count(self.explorer.files, tr!("fichier", "file")), format::size(self.explorer.bytes))));
                if ui.link(tr!("Tout décocher", "Clear selection")).clicked() {
                    self.explorer.clear();
                }
            } else {
                muted(ui, tr!("Coche des fichiers ou des dossiers pour les sortir de l'archive.", "Tick files or folders to extract them from the archive."));
            }
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                if primary(ui, any, tr!("Extraire…", "Extract…")).clicked()
                    && let Some(folder) = rfd::FileDialog::new().set_parent(frame).pick_folder()
                    && let Some(archive) = self.opened.archive.clone()
                {
                    let chosen = Some(self.explorer.selected.clone());
                    self.start_restore(Restore { archive, mode: Mode::Extract(folder), overwrite: false, extras_aside: true, chosen });
                }
            });
        });
    }
}

const ROW: f32 = 32.0;

fn row_ui(ui: &mut Ui, index: usize, row: &Row, toggle: &mut Option<(usize, bool)>, enter: &mut Option<String>) {
    let p = palette(ui);
    let line = Rect::from_min_size(ui.cursor().min, vec2(ui.available_width(), ROW));
    if ui.rect_contains_pointer(line) {
        ui.painter().rect_filled(line, 6.0, p.data_soft);
    }
    ui.horizontal(|ui| {
        ui.set_height(ROW);
        ui.add_space(6.0);
        let mut on = row.picked == row.items.len();
        let some = row.picked > 0 && !on;
        let check = ui.add(Checkbox::without_text(&mut on).indeterminate(some));
        check.widget_info(|| WidgetInfo::selected(Role::CheckBox, true, on, &row.name));
        if check.changed() {
            *toggle = Some((index, on));
        }
        ui.label(icon(if row.folder.is_some() { '\u{E8B7}' } else { '\u{E7C3}' }, 16.0).color(if row.folder.is_some() { p.data } else { p.muted }));
        ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
            let cell = |ui: &mut Ui, width: f32, text: RichText| {
                ui.allocate_ui_with_layout(vec2(width, ROW), Layout::right_to_left(Align::Center), |ui| {
                    ui.set_width(width);
                    ui.label(text);
                });
            };
            ui.add_space(6.0);
            cell(ui, 84.0, strong(format::size(row.size)));
            let known = row.modified > SystemTime::UNIX_EPOCH;
            cell(ui, 140.0, RichText::new(if known { format::date(row.modified) } else { String::new() }).small().color(p.muted));
            cell(ui, 100.0, RichText::new(if row.folder.is_some() { format::count(row.files, tr!("fichier", "file")) } else { String::new() }).small().color(p.muted));
            ui.with_layout(Layout::left_to_right(Align::Center), |ui| match &row.folder {
                Some(folder) => {
                    if ui.add(Button::new(strong(&row.name)).frame(false).truncate()).on_hover_cursor(CursorIcon::PointingHand).clicked() {
                        *enter = Some(folder.clone());
                    }
                }
                None => _ = ui.add(Label::new(&row.name).truncate()),
            });
        });
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn folders_group_and_search_goes_deep() {
        let item = |index, path: &str, dir| Item { index, place: Place::Profile(path.into()), size: 10, modified: SystemTime::now(), dir };
        let items = [item(0, "Documents", true), item(1, r"Documents\a.txt", false), item(2, r"Documents\Sous\b.txt", false), item(3, "c.txt", false)];
        let rows = build(&items, "", "");
        assert_eq!(rows.iter().map(|r| r.name.as_str()).collect::<Vec<_>>(), ["Documents", "c.txt"]);
        assert_eq!((rows[0].files, rows[0].size, rows[0].items.len()), (2, 30, 3));
        assert_eq!(build(&items, "Documents", "").len(), 2);
        assert_eq!(build(&items, "Documents", "B.TXT")[0].name, r"Sous\b.txt");

        let mut s = State { selected: vec![false; 4], rows, ..Default::default() };
        s.set(&items, 0, true);
        s.set(&items, 0, true);
        assert_eq!((s.picked, s.files, s.bytes, s.rows[0].picked), (3, 2, 30, 3));
        s.set(&items, 1, true);
        s.set(&items, 0, false);
        assert_eq!((s.picked, s.files, s.bytes, s.rows[0].picked), (1, 1, 10, 0));
    }
}
