# Simplification: Always Use .wizz.zst Compression

## What Changed

### Previous Approach (Complex)
- **2 formats**: `.wizz` folders (uncompressed) AND `.wizz.zst` files (compressed)
- **Folder picker** for selecting `.wizz` folders
- **Dual validation** - check both `File.Exists()` and `Directory.Exists()`
- **User choice** - "Compress output" checkbox (optional)
- **Confusing** - When to use which format?

### New Approach (Simplified) ✅
- **1 format**: `.wizz.zst` files ONLY (always compressed)
- **File picker** - standard file selection dialog
- **Simple validation** - just `File.Exists()`
- **Compression level** - User chooses in settings (0-9)
- **Clear** - Always same format

## Key Changes

### 1. Always Create .wizz.zst (Even "No Compression")

**Before:**
```
Compress = YES  → .wizz.zst (compressed)
Compress = NO   → .wizz folder (uncompressed)
```

**After:**
```
Compression Level 0 (None)   → .wizz.zst (level 0 - store only)
Compression Level 3 (Low)    → .wizz.zst (level 3 - light compression)
Compression Level 6 (Medium) → .wizz.zst (level 6 - balanced) ✅ DEFAULT
Compression Level 9 (High)   → .wizz.zst (level 9 - maximum)
```

**Result:** Always creates `.wizz.zst`, just with different compression levels.

### 2. Removed Folder Format

**Removed from `ArchiveSettings.cs`:**
```csharp
// ❌ REMOVED
public const string Extension = ".wizz";  // Folder format
public const string ZstdExtension = ".wizz.zst";  // Compressed format

// ❌ REMOVED
public static string GetCompressedExportFileName(string username);

// ❌ REMOVED - Folder validation
if (Directory.Exists(filePath))
{
    var dirName = Path.GetFileName(filePath);
    return dirName.EndsWith(".wizz", StringComparison.OrdinalIgnoreCase);
}
```

**Now:**
```csharp
// ✅ SIMPLE
public const string Extension = ".wizz.zst";  // Always compressed

public static string GetExportFileName(string username) => $"{username}.wizz.zst";

public static bool IsValidArchive(string filePath)
{
    if (!File.Exists(filePath))
        return false;
    
    return filePath.EndsWith(".wizz.zst", StringComparison.OrdinalIgnoreCase);
}
```

### 3. Changed from Folder Picker to File Picker

**Before (Folder Picker):**
```csharp
options |= FOS.FOS_PICKFOLDERS | FOS.FOS_PATHMUSTEXIST | FOS.FOS_FORCEFILESYSTEM;
```

**After (File Picker):**
```csharp
options |= FOS.FOS_FILEMUSTEXIST | FOS.FOS_PATHMUSTEXIST | FOS.FOS_FORCEFILESYSTEM;

// Added file type filter
var fileTypes = new COMDLG_FILTERSPEC[]
{
    new() { pszName = "OpenWizz Profiles", pszSpec = "*.wizz.zst" },
    new() { pszName = "All Files", pszSpec = "*.*" }
};
dialog.SetFileTypes((uint)fileTypes.Length, fileTypes);
```

### 4. Settings Control Compression Level

**User settings UI** should have:

```
Compression Level:
○ None (0)   - Store only, fastest (still creates .wizz.zst)
○ Low (3)    - Light compression, fast
● Medium (6) - Balanced (default)
○ High (9)   - Maximum compression, slower
```

**Backend applies the level:**
```cpp
CompressionOptions options;
options.format = OwCompressionFormat::WizzSecure;  // Always this
options.level = userSelectedLevel;  // 0, 3, 6, or 9
```

## Benefits

### ✅ Simpler Code
- **~80 lines removed** from folder handling
- Single format validation
- No folder picker logic
- Standard file picker

### ✅ Better UX
- **No confusion** - One format to understand
- **Consistent behavior** - Always get `.wizz.zst` files
- **Easy sharing** - Single file (not folder)
- **Clear settings** - Compression level, not yes/no

### ✅ Cleaner Implementation
```
Before: 2 code paths (folder OR file)
After:  1 code path (file only)

Before: 2 validation checks (Directory.Exists + File.Exists)
After:  1 validation check (File.Exists)

Before: 2 dialog types (folder picker OR file picker)
After:  1 dialog type (file picker)
```

### ✅ Better for Users
- **Level 0** = "No compression" but still `.wizz.zst` (consistent format)
- **Level 6** = Default (most users don't need to change)
- **Level 9** = Max compression for archival
- All profiles are same format = easier backup/restore

## Migration Path

### For Existing .wizz Folders

If users have old `.wizz` folders, they can:

1. **Option 1: Convert manually**
   - Import the `.wizz` folder (if old code still present)
   - Export again → Creates `.wizz.zst`

2. **Option 2: Migration tool**
   - Create a simple tool that converts `.wizz` folders to `.wizz.zst`
   - Run once to migrate all old profiles

3. **Option 3: Accept both temporarily**
   - Keep folder support for 1 version
   - Show deprecation warning: "Please re-export this profile"
   - Remove in next version

**Recommendation:** Option 3 for smooth transition.

## Code Changes Summary

### Files Modified

1. **`ui\Helpers\ArchiveSettings.cs`**
   - Removed folder format constants
   - Removed `GetCompressedExportFileName()`
   - Removed folder validation from `IsValidArchive()`
   - Simplified to file-only validation

2. **`ui\Helpers\ProfileSelectionDialog.cs`**
   - Changed from folder picker to file picker
   - Removed `FOS_PICKFOLDERS` flag
   - Added `FOS_FILEMUSTEXIST` flag
   - Added file type filter for `*.wizz.zst`

3. **`ui\MainWindow.Import.cs`**
   - No changes needed! Uses `ArchiveSettings.IsValidArchive()`
   - Automatically works with new file-only validation

### Backend Changes Needed

Update C++ backend to:

1. **Remove `WizzFolder` format:**
```cpp
enum class OwCompressionFormat {
    // ❌ REMOVED: WizzFolder,  // .wizz folder
    WizzSecure      // .wizz.zst with zstd compression (ONLY format)
};
```

2. **Always use compression:**
```cpp
CompressionOptions GetDefaultOptions() {
    CompressionOptions opts;
    opts.format = OwCompressionFormat::WizzSecure;  // Always this
    opts.level = 6;  // Default to medium
    return opts;
}
```

3. **Apply user's compression level:**
```cpp
void SetCompressionLevel(CompressionOptions& opts, int level) {
    opts.level = std::clamp(level, 0, 9);  // 0 = none, 9 = max
}
```

## Testing Checklist

- [ ] **Export with level 0** → Creates `.wizz.zst` (fast, larger file)
- [ ] **Export with level 6** → Creates `.wizz.zst` (balanced)
- [ ] **Export with level 9** → Creates `.wizz.zst` (slow, smallest file)
- [ ] **Import .wizz.zst** → Works regardless of compression level
- [ ] **File picker** → Only shows `*.wizz.zst` files
- [ ] **Validation** → Rejects non-.wizz.zst files
- [ ] **Size comparison:**
  - Level 0: ~100% of original (minimal compression)
  - Level 6: ~50-60% of original (good compression)
  - Level 9: ~40-50% of original (best compression)

## Settings UI Example

```xml
<GroupBox Header="Compression Settings">
    <StackPanel>
        <TextBlock Text="Compression Level:" FontWeight="Bold" Margin="0,0,0,10"/>
        <RadioButton Content="None (Fastest)" IsChecked="{Binding CompressionLevel, Converter={StaticResource LevelConverter}, ConverterParameter=0}"/>
        <RadioButton Content="Low (Fast)" IsChecked="{Binding CompressionLevel, Converter={StaticResource LevelConverter}, ConverterParameter=3}"/>
        <RadioButton Content="Medium (Balanced)" IsChecked="{Binding CompressionLevel, Converter={StaticResource LevelConverter}, ConverterParameter=6}"/>
        <RadioButton Content="High (Best Compression)" IsChecked="{Binding CompressionLevel, Converter={StaticResource LevelConverter}, ConverterParameter=9}"/>
        
        <TextBlock Margin="0,10,0,0" TextWrapping="Wrap" Foreground="Gray">
            All profiles are exported as .wizz.zst files. Compression level affects file size and export speed.
        </TextBlock>
    </StackPanel>
</GroupBox>
```

## Summary

✅ **Unified to single format: `.wizz.zst`**
✅ **Removed ~80 lines of folder handling code**
✅ **Simpler validation and dialog**
✅ **User controls compression level (0-9) in settings**
✅ **Even "None" creates `.wizz.zst` (level 0)**
✅ **Cleaner, more maintainable codebase**

**Result:** One clear, consistent format with configurable compression.
