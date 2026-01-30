# Compression in OpenWizz - How It Actually Works

## The Confusion

You mentioned that "compression using zstd doesn't seem to be applied" - this is because **compression happens during EXPORT, not IMPORT**.

## How Compression Actually Works

### 📤 **EXPORT (Where Compression Happens)**

When exporting a profile, the user has **2 options**:

#### Option 1: Uncompressed Export (Default)
```
User Profile → Export → .wizz folder (uncompressed)
```
- **Format:** `WizzFolder` (directory)
- **Speed:** Fast export
- **Size:** Larger (full size)
- **Use case:** Quick backups, local storage, fast access

#### Option 2: Compressed Export
```
User Profile → Export → .wizz.zst file (zstd compressed)
```
- **Format:** `WizzSecure` (single compressed file)
- **Speed:** Slower export (compression time)
- **Size:** Smaller (typically 40-60% reduction)
- **Use case:** Sharing, archiving, network transfer, storage savings

**How to enable:**
- In Export UI, enable "Compress output" checkbox
- Backend uses zstd library to compress

### 📥 **IMPORT (Where Decompression Happens)**

Import **accepts BOTH formats** and automatically handles them:

#### Importing .wizz folder (uncompressed)
```
.wizz folder → Validate → Import directly
```
- **No decompression needed**
- **Fast import**
- Backend reads folder directly

#### Importing .wizz.zst file (compressed)
```
.wizz.zst file → Decompress with zstd → Import
```
- **Automatic decompression**
- **Slower import** (decompression time)
- Backend transparently decompresses using zstd library

## What Changed in Your Code

### Before (Bug)
```csharp
if (!File.Exists(archivePath))  // ❌ ONLY checks files
{
    ShowWarning("Archive not found");
    return;
}
```
**Problem:** Rejected `.wizz` folders because `File.Exists()` returns `false` for directories!

### After (Fixed) ✅
```csharp
if (!ArchiveSettings.IsValidArchive(archivePath))  // ✅ Checks BOTH files AND folders
{
    ShowWarning("Archive not found");
    return;
}
```

**ArchiveSettings.IsValidArchive()** properly handles:
```csharp
// Check if it's a directory (folder profiles are valid)
if (Directory.Exists(filePath))
{
    var dirName = Path.GetFileName(filePath);
    return dirName.EndsWith(".wizz", StringComparison.OrdinalIgnoreCase);
}

// Check if it's a file
if (!File.Exists(filePath))
    return false;

var fileName = Path.GetFileName(filePath);
return fileName.EndsWith(".wizz.zst", StringComparison.OrdinalIgnoreCase);
```

## Backend Compression Options

The C++ backend has a `CompressionOptions` struct:

```cpp
enum class OwCompressionFormat {
    WizzFolder,     // .wizz folder (DEFAULT - no compression)
    WizzSecure      // .wizz.zst with zstd compression
};

struct CompressionOptions {
    OwCompressionFormat format;  // Which format to use
    int level;                   // Compression level (0-9, default 6)
    bool solidArchive;           // Solid archive mode
    std::wstring password;       // Optional encryption
    // ... security options
};
```

## User Workflow Examples

### Scenario 1: Local Backup (Uncompressed)
```
1. Export Profile → Don't enable compression → Creates user.wizz folder
2. Browse for import → Select user.wizz folder → Import (fast, no decompression)
```

### Scenario 2: Archive/Transfer (Compressed)
```
1. Export Profile → Enable compression → Creates user.wizz.zst file
2. Transfer file (smaller, easier to share)
3. Import on another machine → Select user.wizz.zst → Automatic decompression → Import
```

### Scenario 3: Mixed Workflow
```
1. User has BOTH:
   - old_profile.wizz (folder)
   - new_profile.wizz.zst (compressed)
2. Browse dialog can select EITHER format
3. Backend automatically handles both
```

## Dialog Behavior

### Current Implementation
```csharp
var path = ProfileSelectionDialog.ShowDialog("Select Profile");
```
- Opens **folder picker** (IFileDialog with FOS_PICKFOLDERS)
- User can select `.wizz` folders
- For `.wizz.zst` files, user can manually type path in textbox

### Why Folder Picker?
- `.wizz` folders are the **default format** (most common case)
- Cleaner UX - no confusing file/folder choice dialog
- `.wizz.zst` files can still be used (just type/paste path)

## Summary

✅ **Fixed Import Validation**
- Now correctly accepts both `.wizz` folders and `.wizz.zst` files
- Uses `ArchiveSettings.IsValidArchive()` instead of `File.Exists()`

✅ **Compression is Working**
- Compression happens during **export** (user choice)
- Decompression happens during **import** (automatic)
- Zstd library is built-in to `OpenWizz.dll`

✅ **No Additional Code Needed**
- Backend already handles both formats
- Compression/decompression is transparent
- User just selects the file/folder - backend does the rest

## If You Want Automatic Compression on Import

If you want to **automatically compress uncompressed profiles during import**, you would need to add:

1. **Checkbox in Import UI**: "Compress imported profile"
2. **Backend call**: After importing `.wizz` folder, call compression API
3. **New flow**:
   ```
   .wizz folder → Import → Optionally compress → .wizz.zst
   ```

But this is **not typical** - usually:
- Export = Where you choose compression
- Import = Just import whatever format exists

Let me know if you want to implement automatic compression during import!
