# OpenWizz Features Reference

Complete feature list and technical specifications.

---

## Core Features

### ?? Profile Detection & Enumeration

| Feature | Description |
|---------|-------------|
| **Local Accounts** | Detects all local user profiles |
| **Domain Accounts** | Supports Active Directory domain users |
| **Cached Credentials** | Identifies cached domain profiles |
| **Profile Status** | Active, Inactive, NeverOpened, Orphaned |
| **Size Calculation** | Estimates profile size before export |
| **SID Resolution** | Resolves Security Identifiers |

### ?? Profile Export

| Feature | Description |
|---------|-------------|
| **Documents** | My Documents folder |
| **Desktop** | Desktop files and shortcuts |
| **Downloads** | Downloads folder |
| **Pictures** | Pictures/Photos folder |
| **Videos** | Videos folder |
| **Music** | Music folder |
| **Favorites** | Browser favorites |
| **AppData** | Application data (Roaming) |
| **Registry** | NTUSER.DAT backup |
| **WiFi Profiles** | All saved WiFi networks |
| **Compression** | ZIP archive creation |

### ?? Profile Import

| Feature | Description |
|---------|-------------|
| **Selective Restore** | Choose which folders to restore |
| **Conflict Handling** | Skip or overwrite existing files |
| **Registry Restore** | Optional NTUSER.DAT restoration |
| **WiFi Restore** | Automatic WiFi network import |
| **Path Correction** | Auto-fix user paths in registry |

---

## WiFi Profile Management

### Export Capabilities

- ? All saved WiFi networks
- ? Passwords in clear text (optional)
- ? Network security settings
- ? Connection preferences
- ? XML format for portability

### Import Capabilities

- ? Bulk import from folder
- ? Individual profile import
- ? Automatic network connection
- ? Preserve all settings

### Supported Security Types

| Type | Export | Import |
|------|--------|--------|
| Open | ? | ? |
| WEP | ? | ? |
| WPA-Personal | ? | ? |
| WPA2-Personal | ? | ? |
| WPA3-Personal | ? | ? |
| WPA-Enterprise | ?? | ?? |
| WPA2-Enterprise | ?? | ?? |

?? Enterprise WiFi may require additional configuration after import.

---

## Registry Operations

### NTUSER.DAT Handling

| Operation | Description |
|-----------|-------------|
| **Backup** | Copy NTUSER.DAT via VSS |
| **Restore** | Load and apply registry hive |
| **Path Fixup** | Replace old username references |
| **Dry Run** | Preview changes without applying |

### Registry Keys Processed

```
HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Shell Folders
HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders
HKCU\Software\Microsoft\Office\*
HKCU\Environment
HKCU\Software\*\Recent*
```

---

## VSS (Volume Shadow Copy) Support

### Benefits

- ?? Access locked files (NTUSER.DAT)
- ?? Consistent snapshot of profile
- ?? No need for user to log off
- ?? System files accessible

### Requirements

| Requirement | Status |
|-------------|--------|
| Administrator | Required |
| VSS Service | Must be running |
| Disk Space | ~500MB minimum |
| Windows Version | 10/11 |

### Fallback Behavior

When VSS unavailable:
1. Locked files skipped
2. Warning logged
3. Export continues
4. Summary shows skipped items

---

## User Interface Features

### Modern WPF Design

- ?? Clean, professional appearance
- ?? Responsive layout
- ?? Consistent color scheme
- ?? Accessible controls

### Profile List View

| Column | Description |
|--------|-------------|
| Username | Account name |
| Status | Active/Inactive/Domain |
| Type | Local or Domain |
| Size | Estimated size |
| Path | Profile folder path |

### Stats Dashboard

- ?? Total profiles count
- ?? Active profiles count
- ?? Domain profiles count
- ?? Total storage used

### Search & Filter

- ?? Real-time search
- ?? Filter by profile type
- ?? Filter by status

### Progress Tracking

- ?? Progress bar with percentage
- ?? Status text updates
- ?? File-by-file details (optional)
- ?? Error reporting

---

## Command Line Interface

### Interactive Mode

```
============================================
  OpenWizz v2.0.0 - Professional
  Professional Profile Migration Tool
============================================

[ MAIN MENU ]
----------------------------------------
  1. List User Profiles
  2. Export Profile
  3. Import Profile
  4. Settings
  5. System Diagnostics
  0. Exit

Enter choice:
```

### Non-Interactive Commands

| Command | Short | Description |
|---------|-------|-------------|
| `--help` | `-h` | Show help |
| `--version` | `-v` | Show version |
| `--list` | `-l` | List profiles |
| `--export` | `-e` | Export profile |
| `--import` | `-i` | Import profile |

### Scripting Support

- ? Return codes for automation
- ? Pipe-friendly output
- ? Silent mode available
- ? Batch processing

---

## Keyboard Shortcuts

| Shortcut | Action |
|----------|--------|
| `F5` | Refresh profile list |
| `Ctrl+E` | Export selected profile |
| `Ctrl+I` | Import profile |
| `Ctrl+S` | Open settings |
| `Escape` | Cancel operation |

---

## Configuration Options

### Export Options

| Option | Default | Description |
|--------|---------|-------------|
| Include Documents | ? | Export Documents folder |
| Include Desktop | ? | Export Desktop |
| Include Downloads | ? | Export Downloads |
| Include Pictures | ? | Export Pictures |
| Include Videos | ? | Export Videos |
| Include Music | ? | Export Music |
| Include AppData | ? | Export AppData |
| Include Registry | ? | Export NTUSER.DAT |
| Compress Output | ? | Create ZIP archive |

### Import Options

| Option | Default | Description |
|--------|---------|-------------|
| Restore Documents | ? | Restore Documents folder |
| Restore Desktop | ? | Restore Desktop |
| Restore Downloads | ? | Restore Downloads |
| Restore AppData | ? | Restore AppData |
| Restore Registry | ? | Restore NTUSER.DAT |
| Overwrite Existing | ? | Overwrite conflicts |

### UI Options

| Option | Default | Description |
|--------|---------|-------------|
| Auto-Refresh | ? | Refresh on startup |
| Show Progress | ? | Detailed progress |
| Enable Logging | ? | Write log file |
| Advanced Mode | ? | Show advanced options |

---

## Technical Specifications

### Supported Windows Versions

| Version | Support |
|---------|---------|
| Windows 10 (1903+) | ? Full |
| Windows 10 (older) | ?? Partial |
| Windows 11 | ? Full |
| Windows Server 2019 | ? Full |
| Windows Server 2022 | ? Full |

### Architecture

| Component | Technology |
|-----------|------------|
| Core Engine | C++17, Win32 API |
| User Interface | WPF, .NET 8.0 |
| MVVM Framework | CommunityToolkit.Mvvm |
| Interop | P/Invoke |
| Compression | Windows ZIP API |

### Performance

| Operation | Typical Speed |
|-----------|---------------|
| Profile Scan | < 5 seconds |
| Small Export (< 1GB) | 1-5 minutes |
| Large Export (> 10GB) | 10-30 minutes |
| Import | Similar to export |

### Resource Usage

| Resource | Typical Usage |
|----------|---------------|
| CPU | Low-Medium during copy |
| RAM | < 200MB |
| Disk I/O | High during operations |
| Network | None (local only) |

---

## Logging & Diagnostics

### Log File

Location: `openwizz.log` (same directory as executable)

### Log Levels

| Level | Description |
|-------|-------------|
| INFO | General information |
| SUCCESS | Successful operations |
| WARN | Non-fatal issues |
| ERROR | Operation failures |
| DEBUG | Verbose debugging |

### Log Format

```
[2025-01-02 18:30:45] [INFO] [CoreApi] Initializing CoreApi
[2025-01-02 18:30:45] [SUCCESS] [CoreApi] VSS initialized successfully
[2025-01-02 18:30:46] [INFO] [Discovery] Scanning user profiles
[2025-01-02 18:30:47] [SUCCESS] [Discovery] Found 5 profiles
```

---

## Security Features

### Privilege Management

- ? Automatic privilege elevation
- ? SeBackupPrivilege
- ? SeRestorePrivilege
- ? SeTakeOwnershipPrivilege
- ? SeSecurityPrivilege

### Data Handling

- ?? WiFi passwords exported in clear text
- ?? Registry may contain sensitive data
- ? Temporary files cleaned up
- ? No network transmission

---

## Limitations

### Known Limitations

| Limitation | Workaround |
|------------|------------|
| Cannot export logged-in user's registry | Use VSS or wait for logoff |
| Enterprise WiFi needs reconfiguration | Manual setup after import |
| EFS encrypted files not supported | Decrypt before migration |
| Profile > 100GB slow | Use incremental backup |

### Not Supported

- ? Cross-domain migration
- ? Windows 7/8 profiles
- ? macOS/Linux profiles
- ? Cloud-synced OneDrive files
- ? Encrypted BitLocker drives (without key)

---

## Version History

### v2.0.0 (Current)

- Modern WPF interface
- MVVM architecture
- Enhanced WiFi support
- Improved VSS handling
- Better error reporting

### v1.0.0

- Initial release
- CLI only
- Basic profile migration
- WiFi export/import

---

**OpenWizz** - Professional Windows Profile Migration
