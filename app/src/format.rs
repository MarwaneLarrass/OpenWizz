//! Tailles, nombres, durées et dates, écrits selon la langue choisie.

use crate::lang::english;
use std::time::{Duration, SystemTime};
use windows::Win32::Foundation::{FILETIME, SYSTEMTIME};
use windows::Win32::System::Time::{FileTimeToSystemTime, SystemTimeToTzSpecificLocalTime};

const THIN: char = '\u{a0}';

pub fn size(bytes: u64) -> String {
    let units = if english() { ["", "KB", "MB", "GB", "TB"] } else { ["", "Ko", "Mo", "Go", "To"] };
    let mut value = bytes as f64;
    let mut unit = 0;
    while value >= 1000.0 && unit < units.len() - 1 {
        value /= 1024.0;
        unit += 1;
    }
    if unit == 0 {
        return count(bytes, tr!("octet", "byte"));
    }
    let digits = if unit < 2 || value >= 100.0 { 0 } else { 1 };
    format!("{value:.digits$}{THIN}{}", units[unit]).replace('.', tr!(",", "."))
}

pub fn number(n: u64) -> String {
    let digits = n.to_string();
    let mut out = String::new();
    for (i, c) in digits.chars().enumerate() {
        if i > 0 && (digits.len() - i).is_multiple_of(3) {
            out.push(if english() { ',' } else { THIN });
        }
        out.push(c);
    }
    out
}

/// « 1 fichier », « 12 fichiers ». Zéro est au singulier en français, au pluriel en anglais.
pub fn count(n: u64, word: &str) -> String {
    format!("{}{THIN}{word}{}", number(n), if n > 1 || (n == 0 && english()) { "s" } else { "" })
}

pub fn duration(seconds: u64) -> String {
    match seconds {
        0..60 => format!("{seconds} s"),
        60..3600 => format!("{} min {:02} s", seconds / 60, seconds % 60),
        _ => format!("{} h {:02} min", seconds / 3600, seconds % 3600 / 60),
    }
}

fn local(time: SystemTime) -> Option<SYSTEMTIME> {
    let since = time.duration_since(SystemTime::UNIX_EPOCH).ok()?;
    let ticks = (since.as_secs() + 11_644_473_600) * 10_000_000;
    let file = FILETIME { dwLowDateTime: ticks as u32, dwHighDateTime: (ticks >> 32) as u32 };
    let (mut utc, mut local) = (SYSTEMTIME::default(), SYSTEMTIME::default());
    unsafe {
        FileTimeToSystemTime(&file, &mut utc).ok()?;
        SystemTimeToTzSpecificLocalTime(None, &utc, &mut local).ok()?;
    }
    Some(local)
}

pub fn date(time: SystemTime) -> String {
    const MONTHS: [&str; 12] = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
    let Some(t) = local(time) else { return "—".into() };
    if english() {
        // Le mois en lettres : 03/04 n'est pas le même jour à Londres et à New York.
        return format!("{} {} {}, {:02}:{:02}", t.wDay, MONTHS[t.wMonth as usize - 1], t.wYear, t.wHour, t.wMinute);
    }
    format!("{:02}/{:02}/{} à {:02}:{:02}", t.wDay, t.wMonth, t.wYear, t.wHour, t.wMinute)
}

/// `2026-12-30`, pour un nom de fichier.
pub fn file_date(time: SystemTime) -> String {
    local(time).map_or(String::new(), |t| format!("{}-{:02}-{:02}", t.wYear, t.wMonth, t.wDay))
}

pub fn from_unix(seconds: u64) -> SystemTime {
    SystemTime::UNIX_EPOCH + Duration::from_secs(seconds)
}

pub fn now_unix() -> u64 {
    SystemTime::now().duration_since(SystemTime::UNIX_EPOCH).unwrap_or_default().as_secs()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn french_numbers() {
        assert_eq!([1, 512].map(size), ["1\u{a0}octet", "512\u{a0}octets"]);
        assert_eq!(size(1536 * 1024), "1,5\u{a0}Mo");
        assert_eq!(number(1234567), "1\u{a0}234\u{a0}567");
        assert_eq!(count(1, "fichier"), "1\u{a0}fichier");
        assert_eq!(duration(3725), "1 h 02 min");
    }

    #[test]
    fn english_numbers() {
        crate::lang::set(crate::lang::Lang::English);
        assert_eq!([1, 512].map(size), ["1\u{a0}byte", "512\u{a0}bytes"]);
        assert_eq!(size(1536 * 1024), "1.5\u{a0}MB");
        assert_eq!(number(1234567), "1,234,567");
        assert_eq!([0, 1, 2].map(|n| count(n, "file")), ["0\u{a0}files", "1\u{a0}file", "2\u{a0}files"]);
        // Le 15 du mois à midi : la même date dans tous les fuseaux courants.
        assert!(date(from_unix(1_781_524_800)).starts_with("15 Jun 2026, "));
    }
}
