//! OpenWizz : emporter un profil Windows d'un ordinateur à l'autre.
#![windows_subsystem = "windows"]

#[macro_use]
mod lang;

mod archive;
mod format;
mod job;
mod scan;
mod settings;
mod tasks;
mod ui;
mod volumes;
mod win;

pub const APP: &str = "OpenWizz";

fn main() -> eframe::Result {
    win::only_windows_dlls();
    win::silence_empty_drives();
    let mut args = ui::Args::default();
    let mut list = std::env::args_os().skip(1);
    while let Some(arg) = list.next() {
        let mut value = || list.next();
        match arg.to_str() {
            Some("--page") => args.page = value().and_then(|v| v.into_string().ok()),
            Some("--profile") => args.profile = value().map(Into::into),
            Some("--open") => args.open = value().map(Into::into),
            Some("--screenshot") => args.screenshot = value().map(Into::into),
            Some("--demo") => args.demo = value().and_then(|v| v.into_string().ok()),
            // Une archive glissée sur l'icône de l'application s'ouvre directement.
            _ => {
                args.page = Some("restaurer".into());
                args.open = Some(arg.into());
            }
        }
    }
    ui::run(args)
}
