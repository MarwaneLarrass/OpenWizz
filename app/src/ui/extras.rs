//! Écran « Applications et réseau » : ce que l'archive apporte en plus des fichiers du profil.

use super::*;
use crate::archive::Manifest;
use crate::software;
use crate::system::{self, Machine};

#[derive(Default)]
pub struct State {
    /// Un oui ou un non par application, réseau Wi-Fi et lecteur réseau de l'archive.
    apps: Vec<bool>,
    wifi: Vec<bool>,
    drives: Vec<bool>,
    fonts: bool,
    power: bool,
}

impl State {
    pub fn new(m: &Manifest) -> Self {
        Self { apps: vec![true; m.apps.len()], wifi: vec![true; m.machine.wifi.len()], drives: vec![true; m.machine.drives.len()], fonts: !m.machine.fonts.is_empty(), power: false }
    }
}

/// Éléments cochés.
fn picked<T: Clone>(list: &[T], on: &[bool]) -> Vec<T> {
    list.iter().zip(on).filter(|p| *p.1).map(|p| p.0.clone()).collect()
}

/// Liste à cocher, avec de quoi tout cocher ou décocher d'un coup.
fn checks(ui: &mut Ui, id: &str, on: &mut [bool], name: impl Fn(usize) -> String) {
    let all = on.iter().all(|o| *o);
    if on.len() > 1 && ui.link(if all { tr!("Tout décocher", "Clear selection") } else { tr!("Tout cocher", "Select all") }).clicked() {
        on.fill(!all);
    }
    ScrollArea::vertical().id_salt(id).max_height(260.0).auto_shrink([false, true]).show_rows(ui, 24.0, on.len(), |ui, rows| {
        ui.spacing_mut().interact_size.y = 24.0;
        for i in rows {
            ui.checkbox(&mut on[i], name(i));
        }
    });
}

impl App {
    pub fn extras_page(&mut self, ui: &mut Ui, frame: &eframe::Frame) {
        page(ui, |ui| {
            title(ui, tr!("Applications et réseau", "Apps and network"), tr!("Ce que l'archive apporte en plus des fichiers : applications à réinstaller, réseau et périphériques.", "What the archive brings besides files: apps to reinstall, network and devices."));
            ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                self.archive_card(ui, frame);
                let Some(manifest) = self.opened.archive.as_ref().map(|a| a.manifest.clone()) else { return };
                if manifest.apps.is_empty() && manifest.machine.is_empty() {
                    muted(ui, tr!("Cette archive ne contient ni liste d'applications, ni réglages de l'ordinateur.", "This archive contains no app list and no computer settings."));
                    return;
                }
                if !manifest.apps.is_empty() {
                    card(ui, |ui| self.apps_card(ui, &manifest.apps));
                }
                if !manifest.machine.is_empty() {
                    card(ui, |ui| self.machine_card(ui, &manifest.machine));
                }
            });
        });
    }

    fn apps_card(&mut self, ui: &mut Ui, apps: &[software::Software]) {
        section(ui, &trf!("Applications ({})", "Apps ({})", apps.len()));
        muted(ui, tr!("winget les télécharge et les installe l'une après l'autre, dans leur version la plus récente. Installer une application accepte sa licence. Windows peut demander une confirmation pour chacune.", "winget downloads and installs them one by one, in their latest version. Installing an app accepts its license. Windows may ask for confirmation for each one."));
        checks(ui, "applications", &mut self.extras.apps, |i| {
            let app = &apps[i];
            if app.source == "msstore" { format!("{} (Microsoft Store)", app.id) } else { app.id.clone() }
        });
        let chosen = picked(apps, &self.extras.apps);
        let refused = match () {
            _ if !self.winget => tr!("winget est absent de cet ordinateur. Installe « Programme d'installation d'application » depuis le Microsoft Store.", "winget isn't on this computer. Install “App Installer” from the Microsoft Store."),
            _ if chosen.is_empty() => tr!("Coche au moins une application.", "Tick at least one app."),
            _ => "",
        };
        let count = format::count(chosen.len() as u64, tr!("application", "app"));
        if primary(ui, refused.is_empty(), &trf!("Installer {count}", "Install {count}")).on_disabled_hover_text(refused).clicked() {
            self.begin(tr!("Installation", "Installation"), count, move |job| software::install(&chosen, job));
        }
        if !self.winget {
            notice(ui, refused);
        }
    }

    fn machine_card(&mut self, ui: &mut Ui, m: &Machine) {
        section(ui, tr!("Réseau et périphériques", "Network and devices"));
        let user = std::env::var("USERNAME").unwrap_or_default();
        muted(ui, trf!("Ces réglages s'appliquent au compte ouvert en ce moment : {user}.", "These settings apply to the account that is signed in: {user}."));
        if !self.admin && (!m.wifi.is_empty() || m.power.is_some()) {
            let text = tr!("Sans droits administrateur, les réseaux Wi-Fi ne sont ajoutés que pour ce compte, et un plan d'alimentation personnalisé peut être refusé.", "Without administrator rights, Wi-Fi networks are added for this account only, and a custom power plan may be refused.");
            if locked(ui, text) {
                self.elevate(ui.ctx());
            }
        }
        let x = &mut self.extras;
        if !m.wifi.is_empty() {
            ui.label(strong(tr!("Réseaux Wi-Fi", "Wi-Fi networks")));
            checks(ui, "wifi", &mut x.wifi, |i| {
                let w = &m.wifi[i];
                if w.has_password() { w.name.clone() } else { trf!("{} (sans mot de passe : Windows le demandera)", "{} (no password: Windows will ask for it)", w.name) }
            });
        }
        if !m.drives.is_empty() {
            ui.label(strong(tr!("Lecteurs réseau", "Network drives")));
            checks(ui, "lecteurs", &mut x.drives, |i| format!("{}:  {}", m.drives[i].letter, m.drives[i].path));
        }
        if !m.fonts.is_empty() {
            ui.checkbox(&mut x.fonts, trf!("Activer {} du profil restauré", "Enable {} from the restored profile", format::count(m.fonts.len() as u64, tr!("police", "font"))));
        }
        if let Some(p) = &m.power {
            ui.checkbox(&mut x.power, trf!("Plan d'alimentation : {}", "Power plan: {}", p.name));
        }
        let wanted = Machine {
            wifi: picked(&m.wifi, &x.wifi),
            drives: picked(&m.drives, &x.drives),
            fonts: if x.fonts { m.fonts.clone() } else { vec![] },
            power: m.power.clone().filter(|_| x.power),
            printers: vec![],
        };
        if primary(ui, !wanted.is_empty(), tr!("Remettre en place", "Restore settings")).clicked() {
            self.begin(tr!("Réglages", "Settings"), user, move |job| system::apply(&wanted, job));
        }
        if !m.printers.is_empty() {
            ui.separator();
            ui.label(strong(tr!("Imprimantes à réinstaller", "Printers to reinstall")));
            for p in &m.printers {
                let port = if p.address.is_empty() { &p.port } else { &p.address };
                ui.add(Label::new(format!("{}   {port}", p.name)).truncate()).on_hover_text(trf!("Pilote : {}", "Driver: {}", p.driver));
            }
            if ui.button(tr!("Ouvrir les imprimantes de Windows", "Open Windows printer settings")).clicked() {
                open_page("ms-settings:printers");
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn everything_is_ticked_except_the_power_plan() {
        let mut manifest = Manifest::default();
        manifest.apps = serde_json::from_str(r#"[{"id":"A.A","source":"winget"},{"id":"B.B","source":"winget"}]"#).unwrap();
        manifest.machine = serde_json::from_str(r#"{"drives":[{"letter":"P","path":"\\\\s\\p","user":""}],"power":{"id":"x","name":"Perso","data":""}}"#).unwrap();
        let mut x = State::new(&manifest);
        assert!(x.apps == [true; 2] && x.drives == [true] && x.wifi.is_empty());
        // Changer le plan d'alimentation agit sur tout l'ordinateur : c'est à demander.
        assert!(!x.fonts && !x.power);
        x.apps[0] = false;
        let ids: Vec<String> = picked(&manifest.apps, &x.apps).into_iter().map(|a| a.id).collect();
        assert_eq!(ids, ["B.B"]);
    }
}
