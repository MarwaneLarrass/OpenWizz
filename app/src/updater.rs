//! Vérification des mises à jour. L'interface est prête ; il ne reste que `check` à brancher.

pub const VERSION: &str = env!("CARGO_PKG_VERSION");
pub const RELEASES: &str = "https://github.com/MarwaneLarrass/OpenWizz/releases";

#[allow(dead_code, reason = "seul `Planned` sert tant que `check` n'interroge pas GitHub")]
pub enum Status {
    /// Pas encore en place dans cette version.
    Planned,
    Current,
    Newer(String),
}

/// À appeler dans un fil séparé : la future version attendra une réponse du réseau.
///
/// À brancher ici : lire `https://api.github.com/repos/MarwaneLarrass/OpenWizz/releases/latest` et comparer
/// `tag_name` à `VERSION`. Avant tout téléchargement automatique, contrôler aussi la signature et la somme
/// SHA-256 du fichier `.exe` : une réponse du réseau seule ne prouve rien.
pub fn check() -> Status {
    Status::Planned
}
