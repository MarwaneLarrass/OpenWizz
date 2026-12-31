//! OpenWizz : emporter un profil Windows d'un ordinateur à l'autre.
#![windows_subsystem = "windows"]

#[macro_use]
mod lang;

mod archive;
mod cli;
mod format;
mod job;
mod scan;
mod settings;
mod software;
mod system;
mod tasks;
mod ui;
mod updater;
mod volumes;
mod win;

pub const APP: &str = "OpenWizz";

fn main() -> eframe::Result {
    win::only_windows_dlls();
    win::silence_empty_drives();
    lang::set(settings::Settings::load().language.unwrap_or_else(lang::Lang::of_windows));
    match cli::start() {
        Ok(args) => ui::run(args),
        Err(code) => std::process::exit(code),
    }
}
