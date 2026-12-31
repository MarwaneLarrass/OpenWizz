//! Ligne de commande : `openwizz backup`, `restore` et `info`, sans ouvrir de fenêtre.
//! Sans sous-commande, l'application s'ouvre normalement.

use crate::archive::{Archive, OpenError};
use crate::format;
use crate::job::{Job, Level};
use crate::scan::{self, Profile};
use crate::settings::{Preset, Settings};
use crate::tasks::{self, Account, Backup, Mode, Restore};
use crate::{ui, volumes, win};
use clap::{Parser, Subcommand, ValueEnum};
use std::io::Write;
use std::path::{Path, PathBuf};
use std::sync::{Arc, OnceLock};
use std::time::Duration;

type Res<T> = Result<T, String>;

/// Un mot de passe écrit dans la commande se lirait dans l'historique et la liste des programmes ouverts.
const PASSWORD: &str = "OPENWIZZ_PASSWORD";

#[derive(Parser)]
#[command(name = "openwizz", version, args_conflicts_with_subcommands = true, about = tr!("Emporter un profil Windows d'un ordinateur à l'autre", "Move a Windows profile from one computer to another"), after_help = tr!("Archive protégée : mets son mot de passe dans la variable OPENWIZZ_PASSWORD.\nCode de sortie : 0 si tout va bien, 1 en cas d'échec, 2 si la commande est mal écrite.", "Protected archive: put its password in the OPENWIZZ_PASSWORD variable.\nExit code: 0 on success, 1 on failure, 2 if the command is invalid."))]
pub struct Cli {
    #[command(subcommand)]
    command: Option<Command>,
    #[command(flatten)]
    window: ui::Args,
}

#[derive(Subcommand)]
enum Command {
    #[command(about = tr!("Sauvegarde un profil dans une archive .trans.zip", "Back up a profile to a .trans.zip archive"))]
    Backup {
        #[arg(long, help = tr!("Nom du compte, DOMAINE\\nom ou dossier du profil", "Account name, DOMAIN\\name or profile folder"))]
        profile: String,
        #[arg(long, help = tr!("Archive à créer", "Archive to create"))]
        out: PathBuf,
        #[arg(long, help = tr!("Ce qu'il faut laisser de côté ; sinon, les réglages de l'application", "What to leave out; otherwise, the app's settings"))]
        preset: Option<Preset>,
        #[arg(long, help = tr!("Laisse de côté les caches et les fichiers temporaires", "Leave out caches and temporary files"))]
        exclude_cache: bool,
        #[arg(long, conflicts_with = "force", help = tr!("Met à jour l'archive : copie seulement les fichiers nouveaux ou modifiés", "Update the archive: only copy new or changed files"))]
        update: bool,
        #[arg(long, help = tr!("Remplace l'archive si elle existe déjà", "Replace the archive if it already exists"))]
        force: bool,
    },
    #[command(about = tr!("Remet une archive en place", "Restore an archive"))]
    Restore {
        #[arg(long)]
        archive: PathBuf,
        #[arg(long, help = tr!("create : profil Windows d'un compte existant ; merge : complète un profil ; extract : copie dans un dossier", "create: Windows profile of an existing account; merge: add to a profile; extract: copy to a folder"))]
        mode: RestoreMode,
        #[arg(long, help = tr!("Dossier de destination (merge, extract), ou nom du compte (create ; celui de l'archive par défaut)", "Destination folder (merge, extract), or account name (create; the archive's by default)"))]
        target: Option<PathBuf>,
    },
    #[command(about = tr!("Décrit une archive sans rien extraire", "Describe an archive without extracting anything"))]
    Info {
        #[arg(long)]
        archive: PathBuf,
    },
}

#[derive(Clone, Copy, ValueEnum)]
enum RestoreMode {
    Create,
    Merge,
    Extract,
}

/// Lit la commande. Rend les arguments de la fenêtre, ou exécute la sous-commande et rend son code de sortie.
pub fn start() -> Result<ui::Args, i32> {
    win::attach_console();
    let cli = Cli::try_parse().map_err(|e| {
        // `--help` et `--version` passent aussi par ici, avec le code 0.
        let _ = e.print();
        e.exit_code()
    })?;
    let Some(command) = cli.command else { return Ok(cli.window) };
    match run(command) {
        Ok(()) => Err(0),
        Err(e) => {
            eprintln!("{}", trf!("Erreur : {e}", "Error: {e}"));
            Err(1)
        }
    }
}

fn run(command: Command) -> Res<()> {
    let password = std::env::var(PASSWORD).ok().filter(|p| !p.is_empty());
    match command {
        Command::Backup { profile, out, preset, exclude_cache, update, force } => {
            let mut settings = Settings { history: vec![], ..Settings::load() };
            if let Some(preset) = preset {
                (settings.preset, settings.skip_caches) = (preset, preset.skips_caches());
            }
            settings.skip_caches |= exclude_cache;
            let dest = std::path::absolute(ui::with_extension(&out)).map_err(|e| e.to_string())?;
            let exists = !volumes::existing(&dest).is_empty();
            if update && !exists {
                return Err(trf!("Archive introuvable : {}", "Archive not found: {}", dest.display()));
            }
            if exists && !update && !force {
                return Err(trf!("{} existe déjà. Ajoute --update pour la mettre à jour, ou --force pour la remplacer.", "{} already exists. Add --update to update it, or --force to replace it.", dest.display()));
            }
            let b = Backup { profile: find(&profile, scan::list_profiles())?, settings, excluded: vec![], dest, password, update };
            follow(move |job| tasks::backup(&b, job))
        }
        Command::Restore { archive, mode, target } => {
            let archive = open(&archive, password.as_deref())?;
            let folder = |target: Option<PathBuf>| {
                let target = target.ok_or(tr!("Ajoute --target avec le dossier de destination.", "Add --target with the destination folder."))?;
                std::path::absolute(target).map_err(|e| e.to_string())
            };
            let mode = match mode {
                RestoreMode::Create => {
                    let user = target.map_or(archive.manifest.user.clone(), |t| t.to_string_lossy().into_owned());
                    Mode::NewProfile(Account { domain: archive.manifest.new_domain(), user, ..Default::default() })
                }
                RestoreMode::Merge => Mode::Merge(Profile::from_folder(&folder(target)?)?.path),
                RestoreMode::Extract => Mode::Extract(folder(target)?),
            };
            let r = Restore { archive, mode, overwrite: false, extras_aside: false, chosen: None };
            follow(move |job| r.run(job))
        }
        Command::Info { archive } => {
            describe(&open(&archive, password.as_deref())?);
            Ok(())
        }
    }
}

/// Profil désigné par son nom, `DOMAINE\nom` ou son dossier. Deux comptes du même nom demandent plus de précision.
fn find(name: &str, all: Vec<Profile>) -> Res<Profile> {
    let same = |p: &Profile| p.user.eq_ignore_ascii_case(name) || format!("{}\\{}", p.domain, p.user).eq_ignore_ascii_case(name) || scan::same_path(&p.path, Path::new(name));
    let mut found: Vec<Profile> = all.into_iter().filter(same).collect();
    match found.len() {
        1 => Ok(found.remove(0)),
        0 if Path::new(name).is_absolute() => Profile::from_folder(Path::new(name)),
        0 => Err(trf!("Aucun profil ne s'appelle « {name} ».", "No profile is called “{name}”.")),
        _ => {
            let folders: Vec<String> = found.iter().map(|p| p.path.display().to_string()).collect();
            Err(trf!("Plusieurs profils s'appellent « {name} ». Donne son dossier : {}", "Several profiles are called “{name}”. Give its folder: {}", folders.join(", ")))
        }
    }
}

fn open(path: &Path, password: Option<&str>) -> Res<Archive> {
    Archive::open(path, password).map_err(|e| match e {
        OpenError::NeedPassword => trf!("Cette archive est protégée : mets son mot de passe dans la variable {PASSWORD}.", "This archive is protected: put its password in the {PASSWORD} variable."),
        OpenError::WrongPassword => tr!("Mot de passe refusé.", "Wrong password.").into(),
        OpenError::Other(e) => e,
    })
}

/// Exécute la tâche en écrivant son journal au fur et à mesure. Ctrl+C l'arrête proprement.
fn follow(work: impl FnOnce(&Job) -> Res<crate::job::Report> + Send + 'static) -> Res<()> {
    static JOB: OnceLock<Arc<Job>> = OnceLock::new();
    let job = Job::spawn(|job| {
        job.unattended();
        work(job)
    });
    let _ = JOB.set(job.clone());
    win::on_interrupt(|| JOB.get().is_some_and(|j| {
        j.cancel();
        true
    }));
    let mut shown = 0;
    loop {
        // Le résultat est lu avant le journal : aucune ligne ne peut manquer à la fin.
        let result = job.state().result.clone();
        let lines: Vec<(Level, String)> = job.state().log[shown..].to_vec();
        shown += lines.len();
        for (level, text) in lines {
            // Une sortie fermée (`| head`) n'arrête pas la tâche en plein travail.
            let _ = writeln!(std::io::stdout(), "{}{text}", if level == Level::Warn { "[!] " } else { "" });
        }
        if let Some(result) = result {
            let report = result?;
            println!("\n{}", report.title);
            report.facts.iter().for_each(|(name, value)| line(name, value));
            report.path.iter().for_each(|p| line(tr!("Emplacement", "Location"), &p.display().to_string()));
            return Ok(());
        }
        std::thread::sleep(Duration::from_millis(100));
    }
}

fn line(name: &str, value: &str) {
    println!("  {name}{}{value}", tr!(" : ", ": "));
}

fn describe(a: &Archive) {
    let m = &a.manifest;
    let yes_no = |yes| if yes { tr!("oui", "yes") } else { tr!("non", "no") };
    line(tr!("Compte", "Account"), &if m.domain.is_empty() { m.user.clone() } else { format!("{}\\{}", m.domain, m.user) });
    line(tr!("Ordinateur", "Computer"), &m.computer);
    line("Windows", &m.os);
    if m.created > 0 {
        line(tr!("Créée le", "Created"), &format::date(format::from_unix(m.created)));
    }
    line(tr!("Contenu", "Contents"), &format!("{}, {}", format::count(a.files, tr!("fichier", "file")), format::size(a.bytes)));
    line("Archive", &format::size(a.archive_bytes));
    line(tr!("Protégée par un mot de passe", "Password-protected"), yes_no(a.encrypted));
    line(tr!("Peut recréer un profil Windows", "Can recreate a Windows profile"), yes_no(a.has_registry));
    line(tr!("Applications listées", "Apps listed"), &format::number(m.apps.len() as u64));
    line(tr!("Réseaux Wi-Fi", "Wi-Fi networks"), &format::number(m.machine.wifi.len() as u64));
    let browsers = a.browsers();
    if !browsers.is_empty() {
        println!("[!] {}", ui::browser_warning(&browsers));
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use clap::CommandFactory;

    #[test]
    fn commands_and_window_arguments_are_told_apart() {
        Cli::command().debug_assert();
        let parse = |text: &str| Cli::try_parse_from(std::iter::once("openwizz").chain(text.split(' ').filter(|t| !t.is_empty())));
        assert!(parse("").is_ok_and(|c| c.command.is_none()));
        // Une archive glissée sur l'icône s'ouvre dans la fenêtre.
        let dropped = parse(r"D:\a.trans.zip").unwrap();
        assert!(dropped.command.is_none() && dropped.window.dropped == Some(r"D:\a.trans.zip".into()));
        assert!(parse(r"--page restaurer --open D:\a.trans.zip").is_ok_and(|c| c.window.open.is_some()));
        let Some(Command::Backup { preset, exclude_cache, update, .. }) = parse(r"backup --profile joe --out D:\a --preset bureautique --exclude-cache").unwrap().command else { panic!() };
        assert!(preset == Some(Preset::Office) && exclude_cache && !update);
        assert!(parse(r"restore --archive a.zip --mode extract --target D:\x").is_ok());
        for bad in ["backup", "backup --profile joe --out a --update --force", "restore --archive a.zip --mode autre", "info"] {
            assert!(parse(bad).is_err(), "{bad}");
        }
    }

    #[test]
    fn profiles_are_found_without_guessing() {
        let profile = |domain: &str, path: &str| Profile { domain: domain.into(), user: "Joe".into(), sid: None, path: path.into(), assigned: true, loaded: false, last_used: None };
        let all = || vec![profile("PC", r"C:\Users\Joe"), profile("CORP", r"C:\Users\Joe.CORP")];
        assert!(find("joe", all()).is_err_and(|e| e.contains("Joe.CORP")));
        assert_eq!(find(r"corp\joe", all()).unwrap().path, Path::new(r"C:\Users\Joe.CORP"));
        assert_eq!(find(r"c:\users\joe\", all()).unwrap().domain, "PC");
        assert!(find("lea", all()).is_err());
    }
}
