# Règles relevées dans le programme d'origine

Source : `Transwiz.exe` 1.19.1099 (x86), sorti de l'installeur dont l'empreinte est `511c2c09…d801`
(identique à celle notée au premier passage). Les adresses sont celles du programme d'origine.
Rien n'a été lancé : tout vient de la lecture du code et du guide fourni avec lui.

## Liste des profils — `0x48ca90`
- Profils attribués : `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList`.
- Profils sans compte : sous-dossiers de `ProfilesDirectory` qui contiennent `NTUSER.DAT`,
  sauf `All Users`, `Default User` et `Default`, et sauf ceux déjà attribués.
- Un avertissement est montré la première fois qu'on affiche les profils sans compte.
- Un dossier choisi à la main doit contenir `NTUSER.DAT` (`0x47a980`).

## Sauvegarde — `0x47d850`, `0x475ec0`
- Archive zip (Zip64) nommée `*.trans.zip`, avec un manifeste. Mot de passe facultatif, saisi deux fois.
- « Fast Pack » = aucune compression. Découpage facultatif en volumes de 4 Go (guide, réglage `Span`).
- Lecture à travers un cliché instantané du disque (VSS), pour les fichiers ouverts.
- Les points de jonction (attribut `0x400`) ne sont jamais suivis ni copiés.
- L'archive en cours d'écriture n'est jamais ajoutée à elle-même.
- Fichier illisible, ignoré sans question si :
  - son nom est `index.dat`, `hgfs.dat`, `MSIMGSIZ.DAT`, `FXSAPIDebugLogFile.txt` (`0x475c00`) ;
  - son nom commence par `NTUSER.DAT` ou `UsrClass.dat` ;
  - il n'a pas d'extension, ou `.db .log .log1 .tmp .dat .etl .shadow .ini .lock`,
    ou une extension commençant par `.leveldb` ou `.localstorage` ;
  - il a disparu entre-temps (erreur 2).
- Sinon : Abandonner / Réessayer / Ignorer, avec « toujours ignorer ».
- L'archive est vérifiée après écriture.

## Manifeste — `0x47eb50`
Fichier `transfer.transfer.xml` : `OS`, `Version`, `DomainName`, `LocalComputerName`, `ADsPathComputer`,
`Username`, `UserSid`, `FileCount`, `Path`, `Wallpaper`.

## Fichiers de service dans une archive d'origine — `0x48d5b0`
- `81C5A8FA-085A-43c7-B2D5-0B20CDA20279` : copie de `NTUSER.DAT` (à la racine) ou de `UsrClass.dat`
  (dans `Microsoft\Windows`), utilisée seulement si le vrai fichier manque.
- `ee26c452-2646-43c7-a12c-22f3bf3f2f2e` : fond d'écran.
- `19f5d17c-2c07-4490-aba0-32cd971a4f29` : emplacements des dossiers connus.
- `822868F4-B303-4c0a-A281-58A05E64FD38\` : clés de registre exportées et autres données.

## Restauration — `0x48d5b0`, `0x40c770`, `0x402170`, `0x40ea60`
- Nouveau dossier : `Utilisateurs\nom`, sinon `nom.DOMAINE` (partie avant le premier point, en majuscules),
  sinon `nom.DOMAINE.000` jusqu'à `.999`.
- Droits du dossier : liste protégée, contrôle total hérité pour Système, Administrateurs et l'utilisateur ;
  l'utilisateur devient propriétaire.
- Registre du profil : l'ancien identifiant (SID) est remplacé par le nouveau sur toutes les clés.
- Effacés dans le registre du profil : `IntelliForms\Storage2`, `AppModel\Repository`.
- `Shell Folders` : l'ancien chemin du profil est remplacé par le nouveau (`0x40d050`).
- `ProfileList\<SID>` : `ProfileImagePath` (texte extensible), `CentralProfile` vide, `Flags`, `State`,
  `RefCount`, `ProfileLoadTimeLow`, `ProfileLoadTimeHigh` à 0, `Sid` en binaire.
- `NTUSER.DAT` reçoit les attributs caché + système (6).

## Fusion — `0x48d5b0`, écran 139, guide p. 15
- Fichier plus récent dans l'archive : il remplace. Sinon l'existant est gardé.
- « Écraser » : l'archive gagne toujours.
- Les fichiers de registre du profil existant ne sont jamais remplacés pendant une fusion.

## Dossiers en plus et filtres — `0x482600`, `0x482ce0`, `0x4783e0`, guide p. 21-23
- `Include` : dossiers séparés par `|`, types de fichiers séparés par `*`.
- `ExcludeFolders` : chemins relatifs au profil séparés par `|`. `Exclude` : types séparés par `*`.
- `NoRestore`, ou fichier déjà présent sans `OverWrite` : rangé dans `Transferred Documents`,
  puis `Transferred Documents (1)`, `(2)`…

## Session par défaut — `0x408220`
`Winlogon` : `DefaultUserName`, `DefaultDomainName`, `AutoAdminLogon` = `0`.
`LogonUI` : `LastLoggedOnUser` (`.\nom` pour un compte local), `LastLoggedOnSAMUser`,
`LastLoggedOnDisplayName`, `LastLoggedOnUserSID`, `SelectedUserSID`.

## Ordinateur — `0x489b20`
Renommage par `SetComputerNameEx`, jonction au domaine facultative, redémarrage demandé ensuite.

## Choix propres à cette version (estimés, absents de l'original)
- Fichiers jusqu'à 8 Mo compressés en parallèle, par lots de 8 Mo ; de 8 à 64 Mo, un par un, en parallèle
  aussi ; au-delà, en continu.
- Formats déjà compressés (photos, vidéos, archives) stockés tels quels. Un gros fichier d'un autre type est
  d'abord goûté : s'il ne se réduit pas, il est stocké lui aussi.
- Volumes de 4 Gio moins 1 Mio, pour tenir sur une clé FAT32. Sur un disque FAT32, le découpage est automatique.
- Dossiers personnels déplacés hors du profil (Documents sur un autre disque) signalés avant la sauvegarde.
- Dossiers dont le nom finit par un point ou un espace laissés de côté et signalés : Windows ne sait pas les rouvrir.
- Tolérance de 2 s dans la comparaison des dates : c'est la précision du format zip.
- Fichiers « en ligne seulement » (OneDrive) non téléchargés, mais comptés et signalés.
- Caches et fichiers temporaires ignorés par défaut, réglable.
- Dossiers en plus venus de Windows, de Program Files ou de ProgramData : toujours rangés dans `Transferred Documents`.
- Lien (jonction) qui mène hors du profil à compléter : jamais suivi, ses fichiers vont dans `Transferred Documents`.
  L'emplacement réel est revérifié sur chaque fichier ouvert, au cas où un lien serait posé pendant la copie.
- Dossier d'un nouveau profil protégé dès sa création, avant la copie : `C:\Users` laisse tout le monde lire ce qu'on y crée.
- DLL et programmes de Windows pris seulement dans le dossier de Windows, jamais à côté de l'application.
- Fond d'écran restauré dans `Pictures\Fond d'écran`, sans jamais remplacer une image.
- L'archive est vérifiée avant de remplacer la précédente.
- Disque dur reconnu par sa réponse à `IOCTL_STORAGE_QUERY_PROPERTY` : un seul lot lu à la fois, gros fichiers en dernier,
  un fil pour vérifier et deux pour restaurer. Un disque local qui ne répond pas est traité de la même façon.
- Profil ouvert, en administrateur : un cliché par disque concerné. Sans cliché, le registre est copié par `RegSaveKeyEx`.
- Suppression d'un profil : le compte local par `NetUserDel`, puis le dossier par `DeleteProfileW`. Un compte de domaine
  ou intégré à Windows reste. Refusée si sa session est ouverte, ou si un autre compte
  utilise le même dossier.
- Fichier illisible : un second essai à la fin, avant de l'ignorer ou de poser une question.
- Manifeste `openwizz.json` : `apps` (identifiants winget), `machine` (Wi-Fi, lecteurs, polices, imprimantes, alimentation) et
  `stale` (octets d'anciennes versions). Les versions précédentes ignorent ces champs : le format ne change pas.
- Mise à jour d'une archive : les nouveaux fichiers sont écrits à la fin, à la place de la table du zip, puis une nouvelle table
  oublie les anciennes versions. L'ancienne table est d'abord gardée dans `<archive>.annulation` : une erreur, un arrêt ou une
  coupure de courant remet l'archive comme avant, au plus tard à sa prochaine ouverture.
  Un fichier est repris si sa taille ou sa date (à 2 s près) change ; le registre l'est toujours.
  Si un dossier n'a pas pu être lu, rien n'est retiré de l'archive.
- Choix « Bureautique » et « Développeur » : `target`, `bin` et `obj` ne sont laissés de côté qu'à côté d'un fichier de projet,
  et jamais dans `AppData` ni dans un dossier qui commence par un point.
- winget : lancé par son chemin protégé dans `WindowsApps`, jamais par le `PATH`. Une archive peut être piégée : seules les sources
  `winget` et `msstore` et des identifiants sans caractère spécial sont acceptés, un argument à la fois.
- Wi-Fi décoché par défaut : en administrateur, `netsh` exporte les mots de passe en clair. Sans ces droits, il les chiffre pour cet
  ordinateur seul ; ils sont alors retirés.
- Lecteurs réseau inscrits dans `HKCU\Network` sans s'y connecter : un serveur éteint ne fait rien attendre. Aucun mot de passe n'est copié.
- Ligne de commande : le mot de passe passe par `OPENWIZZ_PASSWORD`, car un argument se lit dans la liste des programmes ouverts.
