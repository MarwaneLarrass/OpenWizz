//! Les deux langues de l'interface. Chaque texte est écrit en français puis en anglais, côte à côte.

use serde::{Deserialize, Serialize};
#[cfg(not(test))]
use std::sync::atomic::{AtomicBool, Ordering::Relaxed};
use windows::Win32::Globalization::GetUserDefaultUILanguage;

#[derive(Clone, Copy, PartialEq, Serialize, Deserialize)]
pub enum Lang {
    French,
    English,
}

impl Lang {
    pub const ALL: [(Self, &str); 2] = [(Self::French, "Français"), (Self::English, "English")];

    /// Langue de Windows, tant que la personne n'a rien choisi. Les essais automatiques sont en français.
    pub fn of_windows() -> Self {
        const FRENCH: u16 = 0x0C;
        if cfg!(test) || unsafe { GetUserDefaultUILanguage() } & 0x3FF == FRENCH { Self::French } else { Self::English }
    }
}

#[cfg(not(test))]
static ENGLISH: AtomicBool = AtomicBool::new(false);

// Chaque essai a sa langue : ils tournent en même temps.
#[cfg(test)]
thread_local!(static ENGLISH: std::cell::Cell<bool> = const { std::cell::Cell::new(false) });

pub fn set(lang: Lang) {
    #[cfg(not(test))]
    ENGLISH.store(lang == Lang::English, Relaxed);
    #[cfg(test)]
    ENGLISH.set(lang == Lang::English);
}

pub fn english() -> bool {
    #[cfg(not(test))]
    return ENGLISH.load(Relaxed);
    #[cfg(test)]
    ENGLISH.get()
}

/// `tr!("français", "anglais")` : le texte dans la langue choisie.
macro_rules! tr {
    ($fr:literal, $en:literal) => {
        if $crate::lang::english() { $en } else { $fr }
    };
}

/// Comme `format!`, avec un modèle par langue.
macro_rules! trf {
    ($fr:literal, $en:literal $($args:tt)*) => {
        if $crate::lang::english() { format!($en $($args)*) } else { format!($fr $($args)*) }
    };
}
