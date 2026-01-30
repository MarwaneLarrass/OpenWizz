# Profile Selection Dialog Solution - Simplified (Always Compressed)

## Problem
The application needed to support importing user profiles. Previously it supported two formats, but this was overly complex.

## Solution: Unified Compression Format

**Always use `.wizz.zst` format** - Simplified approach:
- Single file format: `.wizz.zst` (always uses zstd compression)
- Compression level is configurable in settings (low/medium/heavy)
- Even "no compression" setting creates `.wizz.zst` file (just with level 0)
- Removed old `.wizz` folder format entirely

### Why This Approach?

✅ **Simpler:**
- One format to handle, not two
- No confusion about compressed vs uncompressed
- Easier to document and support

✅ **Better:**
- Consistent file handling
- Always get compression benefits (even at level 0, better than folders)
- Easier to share (single file vs folder)

✅ **Cleaner Code:**
- Removed folder picking logic
- Removed dual-format validation
- Standard file picker only

## Solution Implemented

### Approach: Modern File Picker (Windows 10+)
A **streamlined file-only approach** using Windows 10+ native APIs:
- Modern file picker using IFileDialog COM interface
- Select `.wizz.zst` files only
- Backend automatically decompresses and imports

**Clean, modern, Windows 10+ only!**

### Implementation Details

#### Updated File: `ui\Helpers\ProfileSelectionDialog.cs`
Changed from folder picker to **file picker**:

```csharp
public static string? ShowDialog(string title = "Select Profile")
```

**Changes:**
- ✅ Changed from `FOS_PICKFOLDERS` to `FOS_FILEMUSTEXIST` (file picker)
- ✅ Added file type filter: `*.wizz.zst`
- ✅ Simplified COM flags (removed folder-specific flags)

#### Updated File: `ui\Helpers\ArchiveSettings.cs`
Simplified to single format:

```csharp
public const string Extension = ".wizz.zst";  // Always compressed

public const string FileFilter = 
    "OpenWizz Profiles (*.wizz.zst)|*.wizz.zst|" +
    "All Files (*.*)|*.*";
```

**Removed:**
- ❌ `.wizz` folder format
- ❌ `ZstdExtension` constant (now just `Extension`)
- ❌ `GetCompressedExportFileName()` (use `GetExportFileName()`)
- ❌ Folder validation in `IsValidArchive()`

#### Updated File: `ui\MainWindow.Import.cs`
Simplified validation:

```csharp
// Simple file validation - no folder handling
if (!ArchiveSettings.IsValidArchive(archivePath))
{
    ShowWarning(L("Validation.ArchiveNotFound"));
    return;
}
```

## System Requirements

**Minimum:**
- Windows 10 (version 1809 or later)
- .NET 10 Runtime

**Compression Library:**
- Zstandard (zstd) - Built into `OpenWizz.dll`
- No additional packages needed

## How It Works

### Import Workflow

1. **User clicks "Browse"** button
2. **Modern file picker opens** (filters to `*.wizz.zst`)
3. **User selects** `.wizz.zst` file
4. **Backend automatically decompresses** using zstd
5. **Profile imported**

### Export Workflow

1. **User exports a profile**
2. **Compression level** from settings applied:
   - **None (0)** → Creates `.wizz.zst` with compression level 0
   - **Low (3)** → Creates `.wizz.zst` with compression level 3
   - **Medium (6)** → Creates `.wizz.zst` with compression level 6 (default)
   - **High (9)** → Creates `.wizz.zst` with compression level 9 (best compression)
3. **Always creates `.wizz.zst` file** regardless of setting

### Compression Settings

Users can configure compression level in **Settings**:

```
Compression Level:
○ None (fastest, larger file)
○ Low (fast, good compression)
● Medium (balanced - default)
○ High (slower, best compression)
```

**Important:** Even "None" still creates `.wizz.zst` format (just with compression level 0). This ensures:
- Consistent file format
- All profiles are `.wizz.zst` files
- No confusion about which format to use

## Technical Details

### Removed Complexity

**What Was Removed:**
- ❌ `.wizz` folder format
- ❌ Folder picker dialog
- ❌ Dual-format validation
- ❌ `Directory.Exists()` checks
- ❌ Folder-specific COM flags (`FOS_PICKFOLDERS`)
- ❌ ~80 lines of code related to folder handling

**What Remains:**
- ✅ Single file format: `.wizz.zst`
- ✅ Standard file picker
- ✅ Simple file validation
- ✅ Configurable compression level

### COM Interop Simplified

```csharp
[Flags]
private enum FOS : uint
{
    FOS_FILEMUSTEXIST = 0x00001000,     // File must exist
    FOS_PATHMUSTEXIST = 0x00000800,     // Path must exist
    FOS_FORCEFILESYSTEM = 0x00000040,   // Only file system items
    FOS_NOCHANGEDIR = 0x00000008,       // Don't change working dir
    FOS_DONTADDTORECENT = 0x02000000    // Don't add to recent files
}
```

Removed `FOS_PICKFOLDERS` - now just standard file picker flags.

## Compression Library (Zstandard)

**Built-in to OpenWizz:**
- Native C++ implementation in `OpenWizz.dll`
- Compression levels 0-9 supported
- Level 0 = Store only (minimal compression, fast)
- Level 6 = Default (balanced)
- Level 9 = Maximum compression (slower, smallest file)

**Backend Format:**
```cpp
enum class OwCompressionFormat {
    WizzSecure      // .wizz.zst with zstd compression (ONLY format now)
};

struct CompressionOptions {
    OwCompressionFormat format = WizzSecure;  // Always this
    int level = 6;                            // 0-9, user configurable
    // ... other options
};
```

**Old `WizzFolder` format removed from backend.**

## Usage Example

```csharp
// Simple, clean file picker
var path = ProfileSelectionDialog.ShowDialog("Select Profile to Import");

if (!string.IsNullOrEmpty(path))
{
    // Backend automatically decompresses
    ProcessProfile(path);
}
```

## Testing Checklist

- [ ] Select a `.wizz.zst` file → File picker opens → File selected
- [ ] Try selecting non-.wizz.zst file → Filtered out
- [ ] Cancel file picker → Returns null, no error
- [ ] Export with "None" compression → Still creates `.wizz.zst` (level 0)
- [ ] Export with "High" compression → Creates `.wizz.zst` (level 9, smaller)
- [ ] Import `.wizz.zst` → Automatic decompression works
- [ ] Test on Windows 10 → Works
- [ ] Test on Windows 11 → Works

## Code Quality Notes

✅ **Simplified .NET 10:**
- Single format = simpler code
- File picker only (no folder logic)
- Removed 80+ lines of folder handling
- Standard file validation

✅ **Performance:**
- Faster validation (no dual-format checks)
- Simpler dialog (file picker vs folder picker)
- Less branching in code

✅ **User Experience:**
- Less confusing (one format)
- Compression always applied
- Settings control compression level only

## Summary

The simplified approach provides a **modern, consistent solution**:
- ✅ Single format: `.wizz.zst` only
- ✅ Always compressed (level 0-9)
- ✅ Simpler code (~80 lines removed)
- ✅ Standard file picker (no folder handling)
- ✅ User controls compression level in settings
- ✅ Even "no compression" creates `.wizz.zst` (level 0)

**Build Status:** ✅ **Success** - No compilation errors  
**Target Platform:** Windows 10+ only (version 1809+)  
**Format:** `.wizz.zst` only (zstd compression levels 0-9)
