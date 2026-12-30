# OpenWizz

OpenWizz moves a Windows user profile from one PC to another. It packs your files, desktop, settings and wallpaper into a single archive, then restores them on the new computer.

It is a Windows desktop app written in Rust. The interface is in French.

> **Before you rely on it:** creating a full Windows profile on a new PC has not yet been tested from start to finish. Try it in a virtual machine first, and keep the old PC until you have checked the result.

## Back up a profile

1. Open **Sauvegarder** and choose a profile.
2. Untick the folders you don't want to take.
3. Choose where to save the archive: an external drive, a USB stick or a network folder.

Optional settings:

- Protect the archive with a password (AES-256). A lost password cannot be recovered.
- Split the archive into 4 GB parts. On FAT32 drives, this happens automatically when the profile is larger than that.
- Leave out caches and temporary files.
- Read the archive back at the end to check every file.

OneDrive files that exist only online are not downloaded. The app tells you how many were left out.

## Restore a profile

Open **Restaurer**, choose a `.trans.zip` archive (or its first part, `.001`), then pick one of three options:

| Option | What it does |
|---|---|
| **Créer le profil Windows** | Gives an account its files, desktop and settings back. It can create the account. Needs administrator rights. |
| **Compléter un profil** | Adds the files to a profile already in use, without changing its settings. The newer version of each file is kept unless you choose otherwise. |
| **Extraire dans un dossier** | Copies the files to a folder of your choice. |

OpenWizz can also open archives made with Transwiz.

## Administrator rights

You can back up your own files without them, but files in use and the profile's Windows settings may then be missing. An archive without those settings can't be used to create a full profile. To include them, click **Mode administrateur** in the app before you start.

## Build from source

You need Windows and:

- [Rust](https://rustup.rs), a recent stable version
- the Visual Studio C++ Build Tools, which Rust uses on Windows

```powershell
git clone https://github.com/MarwaneLarrass/OpenWizz.git
cd OpenWizz\app
cargo build --release
```

The program is then at `app\target\release\openwizz.exe`.

To run the tests, from the `app` folder:

```powershell
cargo test
```

## How it works

[app/MECHANICS.md](app/MECHANICS.md) (in French) describes the archive format, the restore rules and the design choices.

The earlier C++/C# version is still in the Git history, up to commit `a50bd87`.

## License

[GNU General Public License v3.0](LICENSE.txt)
