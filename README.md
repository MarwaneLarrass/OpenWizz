# OpenWizz

**Move your Windows profile to another PC: files, desktop, settings and wallpaper, in one archive.**

[![Build](https://github.com/MarwaneLarrass/OpenWizz/actions/workflows/build.yml/badge.svg)](https://github.com/MarwaneLarrass/OpenWizz/actions/workflows/build.yml)

[**Download the latest version**](https://github.com/MarwaneLarrass/OpenWizz/releases/latest) · 64-bit Windows 10 or 11 · English and French

![OpenWizz home screen](docs/home.png)

> [!WARNING]
> Creating a full Windows profile on a new PC has not yet been tested from start to finish. Try it in a virtual machine first, and keep the old PC until you have checked the result.

## Features

- **One archive for a whole profile**, with optional AES-256 password protection.
- **Three ways to restore:** recreate the Windows account, add the files to an existing profile, or just extract them to a folder.
- **Preview before restoring:** see which files would be added or replaced before anything is written.
- **Browse an archive** and extract a single file without restoring everything.
- **Copies profiles that are in use**, when run as administrator.
- **Checks every file** in the archive before it replaces your previous backup.
- **Adapts to your drives:** parallel reads on SSDs, one group of files at a time on hard drives, and 4 GB parts on FAT32 drives.
- **Deletes old profiles** completely, along with their Windows account, and never one that is signed in.
- **Works offline.** It's a single `.exe` with nothing to install.
- **Opens archives made with Transwiz.**

## Get started

1. Download `openwizz.exe` from the [latest release](https://github.com/MarwaneLarrass/OpenWizz/releases/latest).
2. Open it. The program isn't signed, so Windows may show a SmartScreen warning.

The app starts in the language of Windows. You can switch between English and French under **Settings**.

### Back up a profile

1. On the old PC, open **Back up** and choose a profile.
2. If the profile is in use, click **Restart as administrator**. Otherwise its Windows settings can't be copied, and neither can files locked by other programs.
3. Untick the folders you don't want to take.
4. Click **Back up…** and choose where to save the archive: an external drive, a USB stick or a network folder.

> [!IMPORTANT]
> **Without a password, the archive isn't encrypted.** Anyone who gets the file can read everything in it, which can include private documents and browser sessions. Turn on **Protect with a password** and choose a long one. File and folder names stay visible even then.

Keep the password safe: nobody can open the archive without it.

### Restore a profile

> [!CAUTION]
> **Only open archives you trust.** A malicious archive can add programs that run when you sign in, and can write files outside the profile. OpenWizz keeps archives out of the Windows and program folders, but it can't tell whether their contents are safe.

On the new PC, open **Restore** and choose the `.trans.zip` archive, or its first part (`.001`). Then pick an option:

| Option | What it does | Administrator rights |
|---|---|---|
| **Create Windows profile** | Gives an account its files, desktop and settings back. It can create the account for you. | Required |
| **Add to a profile** | Adds the files to a profile already in use, without changing its settings. The newer version of each file is kept, unless you choose otherwise. | Only for another account's profile |
| **Extract to a folder** | Copies the files wherever you want. | Not needed |

If a folder in the existing profile is a link that leads outside it, OpenWizz doesn't follow it: those files go into `Transferred Documents` inside the profile instead, and the log tells you.

![Restoring a profile](docs/restore.png)

### Delete a profile

In **Back up**, choose the profile and click **Delete this profile…** (administrator rights required). This permanently deletes its folder and settings, without using the Recycle Bin. The Windows account is deleted too, so it disappears from the sign-in screen. Domain accounts and accounts built into Windows stay.

You can't delete a profile that is signed in, including your own.

## What isn't copied

- **Installed programs.** Reinstall them on the new PC; the settings they keep in your profile are copied.
- **Online-only OneDrive files.** They stay in the cloud, and the app tells you how many there are.
- **Caches and temporary files**, unless you turn that option off.

## How it copies a profile in use

Windows locks the files that programs are using, including `NTUSER.DAT`, which holds the profile's settings. As administrator, OpenWizz asks Windows for a snapshot of the drive (Volume Shadow Copy) and copies from that, so the locks don't matter and you can keep working. The snapshot is deleted at the end.

If Windows can't create a snapshot, OpenWizz asks it to export the profile's registry instead. Other locked files get a second try, and any that still can't be read are listed in the log.

## Build from source

You need Windows, a recent stable version of [Rust](https://rustup.rs) and the Visual Studio C++ Build Tools.

```powershell
git clone https://github.com/MarwaneLarrass/OpenWizz.git
cd OpenWizz\app
cargo test
cargo build --release
```

The program is then at `target\release\openwizz.exe`.

[app/MECHANICS.md](app/MECHANICS.md) (in French) describes the archive format, the restore rules and the design choices. The earlier C++/C# version is still in the Git history, up to commit `a50bd87`.

## License

[GNU General Public License v3.0](LICENSE.txt)
