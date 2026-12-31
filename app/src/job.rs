//! Une tâche longue : progression, journal, annulation et questions posées à la personne.

use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering::Relaxed};
use std::sync::{Arc, Condvar, Mutex, MutexGuard};
use std::time::{Duration, Instant};

pub fn cancelled_text() -> &'static str {
    tr!("Opération annulée.", "Operation cancelled.")
}

#[derive(Clone, Copy, PartialEq)]
pub enum Level {
    Info,
    Warn,
}

#[derive(Clone, Copy, PartialEq)]
pub enum Answer {
    Abort,
    Retry,
    Ignore,
    AlwaysIgnore,
}

#[derive(Clone, Default)]
pub struct Report {
    pub title: String,
    pub facts: Vec<(String, String)>,
    pub path: Option<PathBuf>,
    pub warnings: usize,
    pub restart: bool,
}

#[derive(Default)]
pub struct State {
    pub step: String,
    pub step_started: Option<Instant>,
    /// L'avancement compte des éléments, pas des octets.
    pub items: bool,
    pub current: String,
    pub log: Vec<(Level, String)>,
    pub question: Option<(String, String)>,
    pub result: Option<Result<Report, String>>,
    answer: Option<Answer>,
    always_ignore: bool,
}

pub struct Job {
    pub done: AtomicU64,
    pub total: AtomicU64,
    pub files: AtomicU64,
    pub started: Instant,
    cancel: AtomicBool,
    state: Mutex<State>,
    wake: Condvar,
}

impl Job {
    pub fn new() -> Self {
        Self {
            done: AtomicU64::new(0),
            total: AtomicU64::new(0),
            files: AtomicU64::new(0),
            started: Instant::now(),
            cancel: AtomicBool::new(false),
            state: Mutex::default(),
            wake: Condvar::new(),
        }
    }

    /// Lance `work` dans un fil séparé ; le résultat arrive dans `state().result`.
    pub fn spawn(work: impl FnOnce(&Job) -> Result<Report, String> + Send + 'static) -> Arc<Job> {
        let job = Arc::new(Job::new());
        let shared = job.clone();
        std::thread::spawn(move || {
            crate::win::keep_awake();
            let result = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| work(&shared)))
                .unwrap_or_else(|_| Err(tr!("Erreur interne inattendue.", "Unexpected internal error.").into()));
            shared.state().result = Some(result);
        });
        job
    }

    pub fn state(&self) -> MutexGuard<'_, State> {
        self.state.lock().unwrap_or_else(|e| e.into_inner())
    }

    pub fn step(&self, text: &str, total: u64) {
        self.done.store(0, Relaxed);
        self.total.store(total, Relaxed);
        self.files.store(0, Relaxed);
        let mut s = self.state();
        s.step = text.into();
        s.items = false;
        s.step_started = Some(Instant::now());
        s.current.clear();
        s.log.push((Level::Info, text.into()));
    }

    /// Étape dont l'avancement compte des éléments, comme des applications.
    pub fn step_items(&self, text: &str, total: u64) {
        self.step(text, total);
        self.state().items = true;
    }

    /// Personne n'est là pour répondre : un fichier illisible est ignoré et noté.
    pub fn unattended(&self) {
        self.state().always_ignore = true;
    }

    pub fn info(&self, text: impl Into<String>) {
        self.state().log.push((Level::Info, text.into()));
    }

    pub fn warn(&self, text: impl Into<String>) {
        self.state().log.push((Level::Warn, text.into()));
    }

    pub fn warnings(&self) -> usize {
        self.state().log.iter().filter(|l| l.0 == Level::Warn).count()
    }

    pub fn current(&self, name: &str) {
        let mut s = self.state();
        s.current.clear();
        s.current.push_str(name);
    }

    pub fn cancel(&self) {
        self.cancel.store(true, Relaxed);
        self.wake.notify_all();
    }

    pub fn cancelled(&self) -> bool {
        self.cancel.load(Relaxed)
    }

    pub fn check(&self) -> Result<(), String> {
        if self.cancelled() { Err(cancelled_text().into()) } else { Ok(()) }
    }

    pub fn ask(&self, file: &str, error: &str) -> Answer {
        let mut s = self.state();
        if s.always_ignore {
            return Answer::Ignore;
        }
        s.question = Some((file.into(), error.into()));
        s.answer = None;
        loop {
            if self.cancelled() {
                s.question = None;
                return Answer::Abort;
            }
            if let Some(a) = s.answer.take() {
                if a == Answer::AlwaysIgnore {
                    s.always_ignore = true;
                }
                return a;
            }
            let wait = self.wake.wait_timeout(s, Duration::from_millis(200));
            s = wait.unwrap_or_else(|e| e.into_inner()).0;
        }
    }

    pub fn answer(&self, a: Answer) {
        let mut s = self.state();
        s.question = None;
        s.answer = Some(a);
        self.wake.notify_all();
    }

    pub fn progress(&self) -> f32 {
        let total = self.total.load(Relaxed);
        if total == 0 { 0.0 } else { (self.done.load(Relaxed) as f64 / total as f64).min(1.0) as f32 }
    }

    pub fn log_text(&self) -> String {
        let s = self.state();
        s.log.iter().map(|(l, t)| format!("{}{t}\r\n", if *l == Level::Warn { "[!] " } else { "" })).collect()
    }
}
