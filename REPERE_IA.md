# 📌 REPERE_IA - OpenWizz (Automated Agent Context)

## Résumé Exécutif
**OpenWizz** est un utilitaire *open-source* portable permettant la sauvegarde (Export) et la restauration (Import) de profils utilisateur Windows (de type Transwiz). Son objectif principal est d'assurer une migration sans heurts entre différentes machines (ex: Windows 10 vers Windows 11) sans nécessiter d'installation préalable ni dépendances tierces sur la machine cible ("Zero-Install"). 
La stack est bâtie sur une **Architecture Hybride Découplée** :
- **Backend (Core) :** C++17/20 natif hautes performances (app, dll, lib).
- **Frontend (Interface) :** .NET WPF C# gérant l'orchestration et l'IHM.

## Plan de Navigation
- `/src/native/` : Moteur de base en C++ contenant la logique métier (I/O intensifs, VSS, manipulation du registre et appel aux API Win32). 
  - `lib/` (OpenWizz.Core) : Librairie statique au cœur du moteur.
  - `dll/` : Librairie dynamique exportant les fonctions natives via `extern "C"`.
  - `app/` : Application console pour débugger le moteur natif C++.
- `/src/dotnet/OpenWizz.UI/` : Interface graphique en C# (WPF) gérant l'interaction utilisateur et l'appel de la DLL via P/Invoke.
- `/tests/` : Jeux de tests portables (incluant `/tests/native/`).
- `/OpenWizz.UI.UnitTests/` : Tests unitaires côté interface .NET.
- `/docs/` : Documentation du projet. Contient notamment `/docs/ai/` pour le contexte d'architecture de haut niveau.
- `/scripts/` : Utilitaires potentiels (PowerShell/Bat) pour le système et la CI.
- `/vcpkg/` et `/vcpkg_installed/` : Gestionnaire de paquets C++ et bibliothèques compilées.

## Points de Vérité (Types, Interfaces et Contexte Métier)
- **Frontière d'exécution (Interop)** : Les prototypes d'export (C++) avec `extern "C"` et leurs traductions C# (P/Invoke) dictent l'orchestration de migration.
- **Logique Métier Centrale** :
  - **Export** : Manipulation de VSS (Volume Shadow Copy) et encapsulation de 7z pour capturer des fichiers verrouillés sans perte d'intégrité (NTUSER.DAT).
  - **Import** : Mécanismes C++ de registre (`RegLoadKey`, modification des SSID) et `PrincipalContext` C# pour la traduction de sécurité (ACLs, Domain/Local/AzureAD).
- **Orchestration d'UI** : Concurrence gérée par `QueueManager` (WPF C#), isolation stricte via MVVM.
- **Règles métier IA & Utilisateur** : Les journaux de log doivent être classifiés par niveau de gravité (INFO, WARN, ERROR). 

## Dépendances Critiques
1. **API Win32 Intégrée (C++)** : Administration système (Advapi32, `NetUserAdd`, `LsaAddAccountRights`, `AdjustTokenPrivileges`).
2. **7z / ar.exe** : Mécanismes d'archivage embarqués performants (.wizz, .zip, .7z) garantissant la portabilité.
3. **Volume Shadow Copy Service (VSS)** : Technologie de capture de fichiers en cours d'utilisation par le système.
4. **VCPkg** : Gestionnaire de dépendances C++.
5. **.NET (C#) & WPF** : Framework de présentation en interface utilisateur.

## Notes pour l'IA (Instructions pour les futures modifications code)
- **Portabilité "Zero-Install"** : Fonctionnement impératif depuis une clé USB. Ne pas considérer les exécutables 3rd party pré-installés.
- **Tolérance Zéro à l'Erreur Silencieuse** : Ne **jamais** omettre une erreur ("Silent Failure"). Capturer les Exit Codes et stderr. Propager rigoureusement tous les crashs C++ vers le C# via des codes structurés (pas de simples booléens). 
- **Sécurité et Permissions avancées** : Vigilance absolue sur la DPAPI (clés liées au mot de passe utilisateur, EFS), SIDs et packages Appx (UWP). L'ignorance des ACLs corrompt les applications de l'OS cible.
- **Règle des scripts** : Tout script d'installation ou de déploiement dépassant 3 lignes doit être stocké dans un fichier physique (`.ps1` ou `.bat`) : aucune demande de copier-coller brut de script dans le terminal (à la rigueur, donner la commande d'exécution unique).
- **Chemins Longs** : L'AppData dépasse fréquemment `MAX_PATH` (260 char). Employer le préfixe `\\?\` en Win32 ou s'appuyer sur `std::filesystem` pour l'I/O sécurisé.
- **Édition C# (.NET)** : Toujours vérifier si une fonction asynchrone est déjà définie dans de gros fichiers (ex: `QueueManager`) afin de parer les doublons. Favoriser l'approche `Dispatcher` asynchrone plutôt que d'obstruer le thread UI.
- **Édition C++** : Privilégier la gestion mémoire stricte (RAII, C++17/20 smart pointers). Ni `malloc`, ni `free`. S'assurer de la résolution des avertissements SonarQube et compilateur.
- **Pre-flight Checks** : Toujours valider les opérations I/O (tests "Zero-Byte") et vérifier les journaux disques (`export.log`, `import.log`) lors du développement d'une fonctionnalité.
