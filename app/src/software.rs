//! Applications installées : leur liste part dans l'archive, et `winget` les réinstalle au retour.

use crate::format;
use crate::job::{Job, Report};
use crate::win::{self, TempFolder};
use serde::{Deserialize, Serialize};
use std::process::Command;
use std::sync::atomic::Ordering::Relaxed;
use std::time::Duration;

type Res<T> = Result<T, String>;

#[derive(Clone, PartialEq, Debug, Serialize, Deserialize)]
pub struct Software {
    pub id: String,
    pub source: String,
}

impl Software {
    /// Une archive peut venir de n'importe où : seulement un identifiant ordinaire, d'un catalogue de Microsoft.
    pub fn valid(&self) -> bool {
        ["winget", "msstore"].contains(&self.source.as_str())
            && self.id.len() <= 128
            && self.id.starts_with(|c: char| c.is_alphanumeric())
            && self.id.chars().all(|c| c.is_alphanumeric() || ".-_+".contains(c))
    }
}

/// `winget`, par son chemin protégé dans `Program Files` : le raccourci du profil pourrait être remplacé.
fn winget() -> Option<Command> {
    let path = win::package_folder("Microsoft.DesktopAppInstaller_8wekyb3d8bbwe")?.join("winget.exe");
    path.is_file().then(|| Command::new(path))
}

pub fn available() -> bool {
    winget().is_some()
}

fn missing() -> String {
    tr!("winget est absent de cet ordinateur. Installe « Programme d'installation d'application » depuis le Microsoft Store.", "winget isn't on this computer. Install “App Installer” from the Microsoft Store.").into()
}

/// Liste des applications que `winget` saura réinstaller.
pub fn export(job: &Job) -> Res<Vec<Software>> {
    let mut command = winget().ok_or_else(missing)?;
    let folder = TempFolder::new("applications").map_err(|e| e.to_string())?;
    let file = folder.0.join("applications.json");
    command.args(["export", "--accept-source-agreements", "--disable-interactivity", "--output"]).arg(&file);
    win::run(&mut command, Some(Duration::from_secs(90)), &|| job.cancelled())?;
    parse(&std::fs::read(&file).map_err(|_| tr!("winget n'a rien rendu", "winget returned nothing"))?)
}

fn parse(json: &[u8]) -> Res<Vec<Software>> {
    let json: serde_json::Value = serde_json::from_slice(json).map_err(|e| e.to_string())?;
    let list = |v: &serde_json::Value, name: &str| v[name].as_array().cloned().unwrap_or_default();
    let mut all = vec![];
    for source in list(&json, "Sources") {
        let name = source["SourceDetails"]["Name"].as_str().unwrap_or_default().to_string();
        all.extend(list(&source, "Packages").iter().filter_map(|p| Some(Software { id: p["PackageIdentifier"].as_str()?.into(), source: name.clone() })));
    }
    all.retain(Software::valid);
    all.sort_by_key(|s| (s.source != "winget", s.id.to_lowercase()));
    Ok(all)
}

#[derive(Debug, PartialEq)]
enum Outcome {
    Installed,
    Restart,
    Already,
    Failed(String),
}

/// Sens des codes rendus par `winget` (`winget error <code>` en donne la liste).
fn outcome(code: i32) -> Outcome {
    match code as u32 {
        0 => Outcome::Installed,
        0x8A15_0109 => Outcome::Restart,
        0x8A15_0061 | 0x8A15_002B => Outcome::Already,
        0x8A15_0014 => Outcome::Failed(tr!("absente du catalogue de winget", "not in the winget catalog").into()),
        0x8A15_0010 => Outcome::Failed(tr!("aucune version pour cet ordinateur", "no version for this computer").into()),
        0x8A15_0056 => Outcome::Failed(tr!("refuse d'être installée en administrateur : recommence sans ces droits", "can't be installed as administrator: try again without those rights").into()),
        code => Outcome::Failed(trf!("code 0x{code:08X}", "code 0x{code:08X}")),
    }
}

/// Installe une application après l'autre. L'arrêt attend la fin de celle en cours : la couper la laisserait à moitié installée.
pub fn install(list: &[Software], job: &Job) -> Res<Report> {
    let (mut installed, mut already, mut failed, mut restart) = (0, 0, 0, false);
    job.step_items(tr!("Installation des applications", "Installing apps"), list.len() as u64);
    for app in list.iter().filter(|a| a.valid()).take_while(|_| !job.cancelled()) {
        let id = &app.id;
        job.current(id);
        let mut command = winget().ok_or_else(missing)?;
        command.args(["install", "--id", id, "--source", &app.source, "--exact", "--silent", "--no-upgrade"]);
        command.args(["--accept-package-agreements", "--accept-source-agreements", "--disable-interactivity"]);
        match outcome(win::run(&mut command, None, &|| false)?) {
            Outcome::Already => {
                already += 1;
                job.info(trf!("Déjà présente : {id}", "Already installed: {id}"));
            }
            Outcome::Failed(why) => {
                failed += 1;
                job.warn(trf!("Échec : {id} ({why})", "Failed: {id} ({why})"));
            }
            done => {
                installed += 1;
                restart |= done == Outcome::Restart;
                job.info(trf!("Installée : {id}", "Installed: {id}"));
            }
        }
        job.done.fetch_add(1, Relaxed);
    }
    let left = list.len() as u64 - installed - already - failed;
    let mut facts = vec![
        (tr!("Installées", "Installed").to_string(), format::number(installed)),
        (tr!("Déjà présentes", "Already installed").into(), format::number(already)),
        (tr!("Échecs", "Failed").into(), format::number(failed)),
    ];
    if left > 0 {
        facts.push((tr!("Non traitées", "Not processed").into(), format::number(left)));
    }
    let title = if job.cancelled() { tr!("Installation arrêtée", "Installation stopped") } else { tr!("Applications traitées", "Apps processed") };
    Ok(Report { title: title.into(), facts, path: None, warnings: job.warnings(), restart })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_ordinary_identifiers_are_kept() {
        let json = br#"{"Sources":[
            {"Packages":[{"PackageIdentifier":"Mozilla.Firefox"},{"PackageIdentifier":"--override"},{"PackageIdentifier":"a b"},{"PackageIdentifier":"Notepad++.Notepad++"}],"SourceDetails":{"Name":"winget"}},
            {"Packages":[{"PackageIdentifier":"Piege.App"}],"SourceDetails":{"Name":"ailleurs"}},
            {"Packages":[{"PackageIdentifier":"9NBLGGH4NNS1"}],"SourceDetails":{"Name":"msstore"}}]}"#;
        let ids: Vec<String> = parse(json).unwrap().into_iter().map(|s| s.id).collect();
        assert_eq!(ids, ["Mozilla.Firefox", "Notepad++.Notepad++", "9NBLGGH4NNS1"]);
        assert!(parse(b"rien").is_err());
    }

    #[test]
    fn an_unknown_app_is_a_failure_not_a_stop() {
        assert_eq!(outcome(0x8A15_0061_u32 as i32), Outcome::Already);
        assert_eq!(outcome(5), Outcome::Failed("code 0x00000005".into()));
        // Cette application n'existe pas : rien ne peut être installé.
        if !available() {
            return;
        }
        let job = Job::new();
        let list = [Software { id: "OpenWizz.Essai.Inexistant".into(), source: "winget".into() }];
        let report = install(&list, &job).unwrap();
        assert_eq!((report.facts[0].1.as_str(), report.facts[2].1.as_str(), report.warnings), ("0", "1", 1), "{}", job.log_text());
    }
}
