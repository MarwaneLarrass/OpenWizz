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
- **Preview before backing up or restoring:** see the size, what is left out, and which files would be added or replaced, before anything is written.
- **Ready-made choices:** everything, office files only, or a developer's profile without `node_modules` and build folders.
- **Updates an archive:** only new and changed files are added.
- **Lists your apps** and reinstalls them on the new PC with [winget](https://learn.microsoft.com/windows/package-manager/).
- **Takes along network drives, fonts, the power plan and, if you want, Wi-Fi networks**, and lists your printers.
- **Browse an archive** and extract a single file without restoring everything.
- **Copies profiles that are in use**, when run as administrator.
- **Checks every file** in the archive before it replaces your previous backup.
- **Adapts to your drives:** parallel reads on SSDs, one group of files at a time on hard drives, and 4 GB parts on FAT32 drives.
- **Deletes old profiles** completely, along with their Windows account, and never one that is signed in.
- **Works offline**, except to reinstall apps. It's a single `.exe` with nothing to install.
- **Has a [command line](#command-line)** for scripts.
- **Opens archives made with Transwiz.**

## Get started

1. Download `openwizz.exe` from the [latest release](https://github.com/MarwaneLarrass/OpenWizz/releases/latest).
2. Open it. The program isn't signed, so Windows may show a SmartScreen warning.

The app starts in the language of Windows. You can switch between English and French under **Settings**.

### Back up a profile

1. On the old PC, open **Back up** and choose a profile.
2. If the profile is in use, click **Restart as administrator**. Otherwise its Windows settings can't be copied, and neither can files locked by other programs.
3. Under **What do you want to take?**, pick a choice:

   | Choice | What it takes |
   |---|---|
   | **Standard** | The whole profile, except caches. |
   | **Office** | The same, without games and their saves, virtual machines, `node_modules`, build folders and developer tool caches. |
   | **Developer** | Keeps settings such as `.gitconfig`, `.ssh`, the terminal and VS Code extensions; leaves out caches, `node_modules`, and the `target`, `bin` and `obj` folders of a project. |
   | **Full** | Everything, except Windows temporary files. |

4. Check the preview, and untick the folders you don't want to take.
5. Click **Back up…** and choose where to save the archive: an external drive, a USB stick or a network folder.

Next time, click **Update…** and choose the same archive to add only what changed. Files deleted from the profile leave the archive too. Replaced files still take up space in it, so make a new backup from time to time. An archive split into parts can't be updated.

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

### Reinstall apps and bring back settings

Open **Apps and network** and choose the archive.

- **Apps:** tick the ones you want, and winget installs their latest versions one by one. Apps that winget doesn't know aren't listed.
- **Network and devices:** Wi-Fi networks, network drives, fonts and the power plan are restored for the account that is signed in. A drive letter already in use is never replaced. Printers are only listed, because each one needs its own driver.

Wi-Fi networks are only saved if you tick the option. Their passwords are included only when OpenWizz runs as administrator, and anyone who opens the archive can read them unless you protect it with a password.

### Delete a profile

In **Back up**, choose the profile and click **Delete this profile…** (administrator rights required). This permanently deletes its folder and settings, without using the Recycle Bin. The Windows account is deleted too, so it disappears from the sign-in screen. Domain accounts and accounts built into Windows stay.

You can't delete a profile that is signed in, including your own.

## What isn't copied

- **Installed programs.** The archive only lists them, so that winget can reinstall them. The settings they keep in your profile are copied.
- **Saved browser passwords and cookies** are copied, but Chrome, Edge, Brave and other Chromium browsers can't open them on another PC: Windows encrypts them for one computer only. Turn on browser sync, or export the passwords to CSV, before you leave the old PC.
- **Online-only OneDrive files.** They stay in the cloud, and the app tells you how many there are.
- **Caches and temporary files**, unless you turn that option off.

## Command line

Without arguments, `openwizz.exe` opens its window. With a command, it runs in the terminal:

```powershell
openwizz backup --profile "Joe" --out "E:\joe" --preset developer
openwizz backup --profile "Joe" --out "E:\joe" --update
openwizz info --archive "E:\joe.trans.zip"
openwizz restore --archive "E:\joe.trans.zip" --mode extract --target "D:\Joe"
```

| Option | Values |
|---|---|
| `--preset` | `standard`, `office`, `developer` or `full`. Without it, the app's settings apply. |
| `--exclude-cache` | Leaves out caches and temporary files. |
| `--update`, `--force` | Update an existing archive, or replace it. Otherwise it is never touched. |
| `--mode` | `create` (Windows profile of an account that already exists), `merge` (add to the profile folder given by `--target`) or `extract`. |

The password of a protected archive goes in the `OPENWIZZ_PASSWORD` environment variable. The exit code is 0 on success, 1 on failure and 2 if the command is invalid.

OpenWizz is a window program, so an interactive terminal doesn't wait for it to finish. To wait, use a `.bat` file, `start /wait openwizz …` in Command Prompt, or `openwizz … | Out-Host` in PowerShell. Run the terminal as administrator to copy a profile in use.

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
