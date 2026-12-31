//! Couleurs, polices et petits éléments communs à tous les écrans.

use eframe::egui::*;
use std::sync::Arc;

pub struct Palette {
    pub background: Color32,
    pub card: Color32,
    pub text: Color32,
    pub muted: Color32,
    pub line: Color32,
    pub accent: Color32,
    pub on_accent: Color32,
    pub data: Color32,
    pub data_soft: Color32,
    pub warn: Color32,
    pub warn_soft: Color32,
    pub sidebar: Color32,
    /// Une couleur par type de fichier, dans l'ordre de `scan::kinds`.
    pub kinds: [Color32; 8],
    pub shadow: Shadow,
}

const fn hex(c: u32) -> Color32 {
    Color32::from_rgb((c >> 16) as u8, (c >> 8) as u8, c as u8)
}

static LIGHT: Palette = Palette {
    background: hex(0xF3F6F6),
    card: hex(0xFFFFFF),
    text: hex(0x14262C),
    muted: hex(0x566A71),
    line: hex(0xD8E1E3),
    accent: hex(0xC7431E),
    on_accent: hex(0xFFFFFF),
    data: hex(0x1F7A80),
    data_soft: hex(0xDCEBEB),
    warn: hex(0x7A4F00),
    warn_soft: hex(0xFFF1D1),
    sidebar: hex(0x12303A),
    kinds: [hex(0x1F7A80), hex(0xD5562F), hex(0xDA9A1E), hex(0x3D70B8), hex(0x7C5CAA), hex(0xC3558C), hex(0x5F8E3B), hex(0x9BABB1)],
    shadow: Shadow { offset: [0, 1], blur: 6, spread: 0, color: Color32::from_black_alpha(14) },
};

static DARK: Palette = Palette {
    background: hex(0x0F1A1E),
    card: hex(0x18272C),
    text: hex(0xE6EFF0),
    muted: hex(0x9BAEB4),
    line: hex(0x2A3F46),
    accent: hex(0xF0764F),
    on_accent: hex(0x1E0B04),
    data: hex(0x55B7BB),
    data_soft: hex(0x20393E),
    warn: hex(0xF3C76B),
    warn_soft: hex(0x3A2F17),
    sidebar: hex(0x0A1316),
    kinds: [hex(0x55B7BB), hex(0xF0764F), hex(0xEFBE5C), hex(0x7FA9E8), hex(0xB297DE), hex(0xE58FB8), hex(0x9BC774), hex(0x6F858D)],
    shadow: Shadow::NONE,
};

/// Textes de la barre de navigation, sombre dans les deux thèmes.
pub const NAV_LIGHT: Color32 = hex(0xE9F2F3);
pub const NAV_SOFT: Color32 = hex(0x9FB9C0);
const RADIUS: CornerRadius = CornerRadius::same(12);

pub fn palette(ui: &Ui) -> &'static Palette {
    if ui.visuals().dark_mode { &DARK } else { &LIGHT }
}

pub fn bold() -> FontFamily {
    FontFamily::Name("bold".into())
}

fn icons() -> FontFamily {
    FontFamily::Name("icons".into())
}

pub fn install(ctx: &Context, dark: bool) {
    let mut fonts = FontDefinitions::default();
    let root = std::env::var_os("SystemRoot").unwrap_or("C:\\Windows".into());
    let dir = std::path::PathBuf::from(root).join("Fonts");
    let mut add = |family: FontFamily, name: &str, files: &[&str]| {
        let data = files.iter().find_map(|f| std::fs::read(dir.join(f)).ok());
        // Sans la police de Windows, celle fournie avec egui prend le relais.
        let mut list = fonts.families.get(&FontFamily::Proportional).cloned().unwrap_or_default();
        if let Some(data) = data {
            fonts.font_data.insert(name.into(), Arc::new(FontData::from_owned(data)));
            list.insert(0, name.into());
        }
        fonts.families.insert(family, list);
    };
    add(FontFamily::Proportional, "texte", &["segoeui.ttf"]);
    add(bold(), "gras", &["seguisb.ttf", "segoeuib.ttf"]);
    add(icons(), "icones", &["SegoeIcons.ttf", "segmdl2.ttf"]);
    ctx.set_fonts(fonts);

    for (theme, p) in [(Theme::Light, &LIGHT), (Theme::Dark, &DARK)] {
        ctx.style_mut_of(theme, |s| {
            s.visuals = visuals(if theme == Theme::Dark { Visuals::dark() } else { Visuals::light() }, p);
            s.text_styles = [
                (TextStyle::Heading, FontId::new(26.0, bold())),
                (TextStyle::Body, FontId::proportional(14.5)),
                (TextStyle::Button, FontId::proportional(14.5)),
                (TextStyle::Small, FontId::proportional(12.5)),
                (TextStyle::Monospace, FontId::monospace(12.5)),
            ]
            .into();
            s.spacing.item_spacing = vec2(8.0, 8.0);
            s.spacing.button_padding = vec2(14.0, 7.0);
            s.spacing.interact_size.y = 32.0;
            s.spacing.icon_width = 18.0;
            s.spacing.icon_spacing = 8.0;
            s.spacing.combo_width = 260.0;
            s.interaction.selectable_labels = false;
        });
    }
    set_dark(ctx, dark);
}

pub fn set_dark(ctx: &Context, dark: bool) {
    ctx.set_theme(if dark { Theme::Dark } else { Theme::Light });
}

fn visuals(mut v: Visuals, p: &Palette) -> Visuals {
    v.panel_fill = p.background;
    v.window_fill = p.card;
    v.window_stroke = Stroke::new(1.0, p.line);
    v.window_corner_radius = CornerRadius::same(12);
    v.extreme_bg_color = p.card;
    v.faint_bg_color = p.data_soft;
    v.selection.bg_fill = p.data;
    v.selection.stroke = Stroke::new(1.0, p.card);
    v.hyperlink_color = p.data;
    v.warn_fg_color = p.warn;
    v.weak_text_color = Some(p.muted);
    let w = &mut v.widgets;
    for (state, fill, stroke) in [
        (&mut w.noninteractive, p.card, p.line),
        (&mut w.inactive, p.card, p.line),
        (&mut w.hovered, p.data_soft, p.data),
        (&mut w.active, p.data_soft, p.data),
        (&mut w.open, p.data_soft, p.data),
    ] {
        state.bg_fill = fill;
        state.weak_bg_fill = fill;
        state.bg_stroke = Stroke::new(1.0, stroke);
        state.fg_stroke = Stroke::new(1.2, p.text);
        state.corner_radius = CornerRadius::same(7);
        state.expansion = 0.0;
    }
    v
}

pub fn icon(code: char, size: f32) -> RichText {
    RichText::new(code).font(FontId::new(size, icons()))
}

pub fn strong(text: impl Into<String>) -> RichText {
    RichText::new(text).family(bold())
}

pub fn title(ui: &mut Ui, text: &str, under: &str) {
    ui.heading(text);
    if !under.is_empty() {
        ui.add_space(-4.0);
        muted(ui, under);
    }
    ui.add_space(10.0);
}

pub fn muted(ui: &mut Ui, text: impl Into<String>) -> Response {
    ui.label(RichText::new(text).color(palette(ui).muted))
}

pub fn card<R>(ui: &mut Ui, add: impl FnOnce(&mut Ui) -> R) -> R {
    let p = palette(ui);
    Frame::new()
        .fill(p.card)
        .stroke(Stroke::new(1.0, p.line))
        .corner_radius(RADIUS)
        .shadow(p.shadow)
        .inner_margin(16)
        .show(ui, |ui| {
            ui.set_width(ui.available_width());
            add(ui)
        })
        .inner
}

pub fn section(ui: &mut Ui, text: &str) {
    ui.label(strong(text).size(16.0));
}

pub fn primary(ui: &mut Ui, enabled: bool, text: &str) -> Response {
    let p = palette(ui);
    let button = Button::new(strong(text).color(p.on_accent)).fill(p.accent).stroke(Stroke::NONE).min_size(vec2(150.0, 38.0));
    ui.add_enabled(enabled, button)
}

/// Bouton réduit à une icône ; `label` sert d'infobulle et de nom pour les lecteurs d'écran.
pub fn icon_button(ui: &mut Ui, code: char, label: &str) -> Response {
    let r = ui.add(Button::new(icon(code, 15.0)).frame(false).min_size(vec2(32.0, 32.0)));
    r.widget_info(|| WidgetInfo::labeled(Role::Button, true, label));
    r.on_hover_text(label)
}

pub fn notice(ui: &mut Ui, text: &str) {
    let p = palette(ui);
    Frame::new().fill(p.warn_soft).corner_radius(8).inner_margin(Margin::symmetric(12, 9)).show(ui, |ui| {
        ui.set_width(ui.available_width());
        ui.horizontal_top(|ui| {
            ui.label(icon('\u{E7BA}', 15.0).color(p.warn));
            ui.add(Label::new(RichText::new(text).color(p.warn)).wrap());
        });
    });
}

pub const LOCK: char = '\u{E72E}';

pub fn restart_text() -> &'static str {
    tr!("Redémarrer en administrateur", "Restart as administrator")
}

/// Raison d'un verrouillage, et de quoi le lever. Vrai si la personne veut relancer en administrateur.
pub fn locked(ui: &mut Ui, text: &str) -> bool {
    let p = palette(ui);
    let frame = Frame::new().fill(p.warn_soft).corner_radius(8).inner_margin(Margin::symmetric(12, 9));
    let inside = frame.show(ui, |ui| {
        ui.set_width(ui.available_width());
        ui.horizontal_top(|ui| {
            ui.label(icon(LOCK, 15.0).color(p.warn));
            ui.add(Label::new(RichText::new(text).color(p.warn)).wrap());
        });
        ui.button(restart_text()).clicked()
    });
    inside.inner
}

/// Bouton grisé avec un cadenas ; `reason` s'affiche au survol. Vide, le bouton est ordinaire.
pub fn lockable(ui: &mut Ui, name: &str, reason: &str) -> Response {
    if reason.is_empty() {
        return ui.button(name);
    }
    let r = ui.add_enabled(false, Button::new((icon(LOCK, 14.0), name)));
    r.widget_info(|| WidgetInfo::labeled(Role::Button, false, name));
    r.on_disabled_hover_text(reason)
}

pub fn badge(ui: &mut Ui, text: &str) {
    let p = palette(ui);
    Frame::new().fill(p.data.gamma_multiply(0.18)).corner_radius(5).inner_margin(Margin::symmetric(7, 2)).show(ui, |ui| {
        ui.label(RichText::new(text).small().color(p.data));
    });
}

pub fn bar(ui: &mut Ui, fraction: f32, size: Vec2, color: Color32) {
    let (rect, r) = ui.allocate_exact_size(size, Sense::hover());
    let radius = size.y / 2.0;
    ui.painter().rect_filled(rect, radius, palette(ui).data_soft);
    let fraction = ui.ctx().animate_value_with_time(r.id, fraction.clamp(0.0, 1.0), 0.25);
    if fraction > 0.0 {
        let width = (rect.width() * fraction).max(size.y);
        ui.painter().rect_filled(Rect::from_min_size(rect.min, vec2(width, size.y)), radius, color);
    }
}

/// Barre partagée entre les types de fichiers. `full` est la quantité qui remplirait toute la largeur.
pub fn kinds_bar(ui: &mut Ui, kinds: &[u64; 8], full: u64, size: Vec2) {
    let p = palette(ui);
    let (rect, _) = ui.allocate_exact_size(size, Sense::hover());
    let radius = (size.y / 2.0) as u8;
    ui.painter().rect_filled(rect, radius, p.data_soft);
    let scale = rect.width() / full.max(1) as f32;
    let visible = |bytes: &u64| *bytes as f32 * scale >= 1.0;
    let (first, last) = (kinds.iter().position(visible), kinds.iter().rposition(visible));
    let mut x = rect.left();
    for (i, bytes) in kinds.iter().enumerate().filter(|k| visible(k.1)) {
        let width = *bytes as f32 * scale;
        let (left, right) = (if Some(i) == first { radius } else { 0 }, if Some(i) == last { radius } else { 0 });
        let corners = CornerRadius { nw: left, sw: left, ne: right, se: right };
        ui.painter().rect_filled(Rect::from_min_size(pos2(x, rect.top()), vec2(width, size.y)), corners, p.kinds[i]);
        x += width;
    }
}

/// Pastille colorée qui porte une icône ou une initiale.
pub fn tile(ui: &Ui, center: Pos2, size: f32, radius: f32, fill: Color32, text: RichText) {
    ui.painter().rect_filled(Rect::from_center_size(center, Vec2::splat(size)), radius, fill);
    let text = WidgetText::from(text.color(palette(ui).card));
    let galley = text.into_galley(ui, Some(TextWrapMode::Extend), f32::INFINITY, TextStyle::Body);
    ui.painter().galley(center - galley.size() / 2.0, galley, palette(ui).card);
}

/// Fond et contour d'un élément cliquable, avec un passage doux d'un état à l'autre.
fn surface(ui: &Ui, rect: Rect, r: &Response, selected: bool, tint: Color32) {
    let p = palette(ui);
    let over = ui.ctx().animate_bool(r.id, r.enabled() && (r.hovered() || r.has_focus()));
    let on = ui.ctx().animate_bool(r.id.with("choisi"), selected);
    let fill = p.card.lerp_to_gamma(p.data_soft, on.max(over * 0.45));
    let stroke = Stroke::new(1.0 + on, p.line.lerp_to_gamma(tint, on.max(over)));
    ui.painter().add(p.shadow.as_shape(rect, RADIUS));
    ui.painter().rect(rect, RADIUS, fill, stroke, StrokeKind::Inside);
}

/// Carte d'accueil : une action principale.
pub fn action(ui: &mut Ui, code: char, tint: Color32, name: &str, text: &str) -> Response {
    let p = palette(ui);
    let (rect, r) = ui.allocate_exact_size(vec2(ui.available_width(), 116.0), Sense::click());
    r.widget_info(|| WidgetInfo::labeled(Role::Button, true, name));
    surface(ui, rect, &r, false, tint);
    tile(ui, rect.left_center() + vec2(46.0, 0.0), 52.0, 14.0, tint, icon(code, 24.0));
    let inner = Rect::from_min_max(rect.min + vec2(88.0, 17.0), rect.max - vec2(16.0, 8.0));
    let mut inside = ui.new_child(UiBuilder::new().max_rect(inner).layout(Layout::top_down(Align::Min)));
    inside.spacing_mut().item_spacing.y = 4.0;
    inside.label(strong(name).size(18.0));
    inside.add(Label::new(RichText::new(text).color(p.muted)).wrap());
    r.on_hover_cursor(CursorIcon::PointingHand)
}

/// Ligne de choix d'un profil, avec son initiale.
pub fn person(ui: &mut Ui, selected: bool, name: &str, lines: [String; 2], tag: &str) -> Response {
    let p = palette(ui);
    let (rect, r) = ui.allocate_exact_size(vec2(ui.available_width(), if tag.is_empty() { 72.0 } else { 98.0 }), Sense::click());
    r.widget_info(|| WidgetInfo::selected(Role::RadioButton, true, selected, name));
    surface(ui, rect, &r, selected, p.data);
    let color = p.kinds[name.bytes().map(usize::from).sum::<usize>() % 7];
    let initial = name.chars().next().unwrap_or('?').to_uppercase().to_string();
    tile(ui, rect.left_top() + vec2(33.0, 36.0), 38.0, 19.0, color, strong(initial).size(17.0));
    let inner = Rect::from_min_max(rect.min + vec2(64.0, 9.0), rect.max - vec2(12.0, 6.0));
    let mut inside = ui.new_child(UiBuilder::new().max_rect(inner).layout(Layout::top_down(Align::Min)));
    inside.spacing_mut().item_spacing.y = 2.0;
    inside.add(Label::new(strong(name).size(15.0)).truncate());
    for line in lines {
        inside.add(Label::new(RichText::new(line).small().color(p.muted)).truncate());
    }
    if !tag.is_empty() {
        inside.add_space(3.0);
        badge(&mut inside, tag);
    }
    r.on_hover_cursor(CursorIcon::PointingHand)
}

/// Ligne de la barre de navigation.
pub fn nav(ui: &mut Ui, code: char, name: &str, selected: bool, enabled: bool) -> Response {
    let sense = if enabled { Sense::click() } else { Sense::hover() };
    let (rect, r) = ui.allocate_exact_size(vec2(ui.available_width(), 40.0), sense);
    r.widget_info(|| WidgetInfo::selected(Role::Button, enabled, selected, name));
    let id = ui.scope_id().with(name);
    let over = ui.ctx().animate_bool(id, enabled && (r.hovered() || r.has_focus()));
    let on = ui.ctx().animate_bool(id.with("choisi"), selected);
    ui.painter().rect_filled(rect, 9.0, Color32::from_white_alpha((13.0 * over + 24.0 * on) as u8));
    let mark = Rect::from_center_size(rect.left_center() + vec2(1.5, 0.0), vec2(3.0, 20.0 * on));
    ui.painter().rect_filled(mark, 1.5, DARK.accent);
    let color = NAV_SOFT.lerp_to_gamma(NAV_LIGHT, on.max(over)).gamma_multiply(if enabled { 1.0 } else { 0.45 });
    let mut inside = ui.new_child(UiBuilder::new().max_rect(rect.shrink2(vec2(16.0, 0.0))).layout(Layout::left_to_right(Align::Center)));
    inside.label(icon(code, 16.0).color(color));
    inside.add_space(6.0);
    inside.label(if selected { strong(name) } else { RichText::new(name) }.color(color));
    if enabled { r.on_hover_cursor(CursorIcon::PointingHand) } else { r }
}

/// Grande option cliquable : icône, titre et explication. `refused` dit pourquoi elle est verrouillée, ou rien.
pub fn choice(ui: &mut Ui, selected: bool, refused: &str, code: char, name: &str, text: &str, height: f32) -> Response {
    let p = palette(ui);
    let enabled = refused.is_empty();
    let sense = if enabled { Sense::click() } else { Sense::hover() };
    let (rect, r) = ui.allocate_exact_size(vec2(ui.available_width(), height), sense);
    r.widget_info(|| WidgetInfo::selected(Role::RadioButton, enabled, selected, name));
    surface(ui, rect, &r, selected && enabled, p.data);
    let inner = rect.shrink2(vec2(13.0, 14.0));
    let mut inside = ui.new_child(UiBuilder::new().max_rect(inner).layout(Layout::top_down(Align::Min)));
    inside.horizontal(|ui| {
        ui.spacing_mut().item_spacing.x = 5.0;
        ui.label(icon(if enabled { code } else { LOCK }, 18.0).color(if enabled { p.data } else { p.muted }));
        ui.label(strong(name).size(14.5).color(if enabled { p.text } else { p.muted }));
    });
    inside.add(Label::new(RichText::new(text).color(p.muted)).wrap());
    if enabled { r.on_hover_cursor(CursorIcon::PointingHand) } else { r.on_hover_text(refused) }
}

/// Une ligne « nom : valeur ».
pub fn fact(ui: &mut Ui, name: &str, value: &str) {
    ui.horizontal(|ui| {
        muted(ui, name);
        ui.with_layout(Layout::right_to_left(Align::Center), |ui| ui.add(Label::new(strong(value)).truncate()));
    });
}

pub fn field(ui: &mut Ui, label: &str, value: &mut String, password: bool) -> Response {
    ui.horizontal(|ui| {
        let size = vec2(180.0, 32.0);
        let name = ui.allocate_ui_with_layout(size, Layout::left_to_right(Align::Center), |ui| {
            ui.set_width(size.x);
            ui.label(label)
        });
        let edit = TextEdit::singleline(value).password(password).desired_width(300.0).margin(Margin::symmetric(10, 7));
        ui.add(edit).labelled_by(name.inner.id)
    })
    .inner
}

pub fn page<R>(ui: &mut Ui, add: impl FnOnce(&mut Ui) -> R) -> R {
    let fill = palette(ui).background;
    let frame = Frame::new().fill(fill).inner_margin(Margin { left: 28, right: 28, top: 22, bottom: 14 });
    CentralPanel::default().frame(frame).show(ui, add).inner
}

/// Barre d'action fixe en bas d'une page.
pub fn footer(ui: &mut Ui, add: impl FnOnce(&mut Ui)) {
    let frame = Frame::new().fill(palette(ui).card).inner_margin(Margin::symmetric(28, 13));
    Panel::bottom("actions").frame(frame).show(ui, |ui| {
        ui.horizontal(|ui| {
            ui.set_min_height(38.0);
            add(ui)
        })
    });
}
