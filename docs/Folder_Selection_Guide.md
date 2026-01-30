# 📁 Selecting .wizz Folders - User Guide

## Problem Fixed
**Old behavior:** When browsing for `.wizz` folders (uncompressed profiles), the folder picker wouldn't let you select the `.wizz` folder directly, and file dialogs couldn't show folders as selectable items.

**New behavior:** OpenWizz now asks you **what type of archive you want to select** - folder OR file - and shows the appropriate picker.

---

## 🎯 How to Select a .wizz Folder

### **New Method (v2.0+): Choice Dialog**

1. Click **"Browse"** in OpenWizz
2. A dialog appears: **"What would you like to select?"**
   - **Click YES** → Select a folder (.wizz profile folder)
   - **Click NO** → Select a file (.zip or .7z archive)
3. If you chose **YES (Folder)**:
   - A folder browser opens
   - Navigate to and **click directly on your .wizz folder**
   - Click **"Select Folder"** or **"OK"**
4. ✅ Done! The folder path is now set.

---

## ✅ Folder Validation

OpenWizz validates folders automatically:

**Valid folders must contain:**
- ✅ Folder name ends with `.wizz`, OR
- ✅ Contains `profile.json`, OR
- ✅ Contains `manifest.json`, OR
- ✅ Contains `NTUSER.DAT`

If the folder doesn't meet these criteria, you'll see a warning and can choose to proceed anyway.

---

## 🔧 Batch Import

For batch import (multiple archives/folders):

1. Click **"Add to Batch"**
2. Choose:
   - **YES** → Add folders (one at a time)
   - **NO** → Add files (multi-select supported)
3. Repeat to add multiple items
4. Click **"Start Batch Import"** when ready

**Note:** You can mix folders and files in the batch queue!

---

## 📊 Before vs After

| Action | Old Behavior | New Behavior (v2.0+) |
|--------|-------------|---------------------|
| **Browse for .wizz folder** | ❌ Couldn't click on folder | ✅ Direct folder selection with validation |
| **Browse for .zip file** | ✅ Worked | ✅ Still works (separate dialog) |
| **Mixed selection** | ❌ Confusing workarounds | ✅ Clear choice: folder OR file |
| **Batch folders** | ❌ Failed | ✅ Works (add one at a time) |
| **Batch files** | ✅ Worked | ✅ Still works (multi-select) |
| **Validation** | None | ✅ Automatic with override option |

---

## 🎬 Step-by-Step Example

**Scenario:** You want to import `C:\Downloads\marwane.elarrass.wizz`

1. **Open OpenWizz** → Go to **Import** tab
2. Click **"Browse"** button
3. Dialog appears: **"What would you like to select?"**
4. Click **"YES"** (because you have a folder)
5. Folder browser opens → Navigate to `C:\Downloads`
6. **Click on** `marwane.elarrass.wizz` folder (it's directly selectable now!)
7. Click **"Select Folder"** or **"OK"**
8. ✅ Archive Path now shows: `C:\Downloads\marwane.elarrass.wizz`
9. Configure import settings and click **"Import Now"**

---

## ⚠️ Troubleshooting

### Issue: "Folder doesn't appear to contain profile data"

**Cause:** The folder doesn't end with `.wizz` and doesn't contain expected profile files.

**Solutions:**
1. **Check the folder contents:**
   - Look for `NTUSER.DAT`, `profile.json`, or `manifest.json`
2. **Rename the folder:**
   - Add `.wizz` extension: `MyProfile` → `MyProfile.wizz`
3. **Use anyway:**
   - Click "Yes" when asked "Use this folder anyway?"

---

### Issue: Can't find my folder in the browser

**Check folder location:**
```powershell
# In PowerShell:
Get-ChildItem "C:\Downloads" -Directory | Where-Object { $_.Name -like "*.wizz" }
```

**Common locations:**
- `C:\Users\YourName\Downloads\`
- `C:\Temp\`
- `D:\Backups\`

---

### Issue: Selected wrong type (folder vs file)

**Solution:**
1. Click **"Browse"** again
2. Choose the **correct option** this time
3. The previous selection will be replaced

---

## 💡 Pro Tips

### Tip 1: Folder naming
Always name your uncompressed profiles with `.wizz` extension for instant validation:
- ✅ `JohnDoe.wizz`
- ✅ `Backup-2024.wizz`
- ❌ `JohnDoe` (will require manual confirmation)

### Tip 2: Batch import workflow
For multiple profiles:
1. Select **all .zip files at once** (multi-select works!)
2. Add **folders one by one** afterwards
3. Total items shown: `5 items in batch queue`

### Tip 3: Direct path entry
You can also paste a path directly into the **Archive Path** textbox:
```
C:\Downloads\marwane.elarrass.wizz
```
No need to use the browser if you know the exact path!

---

## 📝 Technical Details

### Why the change?

**Windows OpenFileDialog limitation:**
- Cannot display **folders** as selectable items in the file list
- Even with `CheckFileExists = false`, folders are hidden
- Requires COM interop workarounds that are unreliable

**Our solution:**
- Separate dialogs for separate purposes
- `FolderBrowserDialog` for folders (100% reliable)
- `OpenFileDialog` for files (works as expected)
- Clear user choice before showing dialog

### Dialog types used

**For folders:**
```csharp
System.Windows.Forms.FolderBrowserDialog
- ShowNewFolderButton = false
- Direct folder selection
- Works with all folder types including .wizz
```

**For files:**
```csharp
Microsoft.Win32.OpenFileDialog
- Multiselect = true (batch only)
- Filter = "*.zip;*.7z"
- Standard file selection
```

---

## 🔗 Related Documentation

- **GPSVC Error Fixes:** [docs/GPSVC_Error_Fixes.md](GPSVC_Error_Fixes.md)
- **Import Process:** [Wiki: Import Guide](https://github.com/yourusername/OpenWizz/wiki)
- **Troubleshooting:** [Wiki: Common Issues](https://github.com/yourusername/OpenWizz/wiki/Troubleshooting)

---

## 📋 Changelog

### v2.0 (Current)
- ✅ Added choice dialog: folder vs file
- ✅ Separate dialogs for folders and files
- ✅ Automatic folder validation
- ✅ Better error messages
- ✅ Manual override option for non-standard folders

### v1.0 (Old)
- ❌ Single file dialog (couldn't select folders)
- ❌ Workaround: type folder name manually
- ❌ No validation

---

**Questions?** Check the [OpenWizz Wiki](https://github.com/yourusername/OpenWizz/wiki) or open an issue on GitHub.


---

## 🔧 Technical Details

### What Changed?

**Before:**
```csharp
// Two-step approach that failed:
1. FolderBrowserDialog (couldn't select .wizz folders)
2. OpenFileDialog (can't select folders at all)
```

**After:**
```csharp
// Single unified dialog with folder support:
OpenFileDialog {
    CheckFileExists = false,   // Allow folders
    ValidateNames = false,     // Allow folder selection
    FileName = "Select Folder or File"  // Hint for users
}
```

### File Dialog Settings
```csharp
CheckFileExists = false   // Don't validate as file
CheckPathExists = false   // Allow typing folder names
ValidateNames = false     // Allow folder selection
Multiselect = true       // (for batch import only)
```

---

## 🚨 Troubleshooting

### Issue: "Selection unclear" warning

**Cause:** The dialog couldn't determine if you selected a file or folder.

**Solution:** 
1. Use **Method 1** (type the folder name)
2. Or wait for the fallback folder browser to appear

---

### Issue: Folder browser doesn't show .wizz folders

**Cause:** Windows treats `.wizz` folders like special files in the tree view.

**Solution:**
1. Navigate to the **parent folder**
2. Select it in the tree
3. Click **OK**
4. Or use **Method 1** (type the folder name)

---

### Issue: Can't find my .wizz folder

**Check:**
```powershell
# In PowerShell, verify folder exists:
Get-ChildItem "C:\Path\To\Folder" -Directory | Where-Object { $_.Name -like "*.wizz" }
```

---

## 📊 Comparison: Before vs After

| Scenario | Before | After |
|----------|--------|-------|
| **Select .wizz folder** | ❌ Fails | ✅ Works (type name) |
| **Select .zip file** | ✅ Works | ✅ Works |
| **Select .7z file** | ✅ Works | ✅ Works |
| **Batch select folders** | ❌ Fails | ✅ Works (type names) |
| **Folder validation** | None | ✅ Checks for profile files |

---

## 💡 Pro Tips

### Tip 1: Drag & Drop (if supported)
Instead of browsing, drag the `.wizz` folder directly into the Archive Path field.

### Tip 2: Copy-Paste Path
1. Right-click the `.wizz` folder in Windows Explorer
2. Hold **Shift** and click **"Copy as path"**
3. Paste into OpenWizz's Archive Path field

### Tip 3: Recent Folders
The dialog remembers your last location, so subsequent selections are faster.

---

## 🔍 Validation Logic

When you select a path, OpenWizz checks:

```csharp
if (Directory.Exists(selectedPath)) {
    // It's a folder
    if (selectedPath.EndsWith(".wizz") || 
        File.Exists(Path.Combine(selectedPath, "profile.json")) ||
        File.Exists(Path.Combine(selectedPath, "manifest.json"))) {
        ✅ Valid .wizz profile folder
    }
} else if (File.Exists(selectedPath)) {
    // It's a file (.zip, .7z, etc.)
    ✅ Valid archive file
}
```

---

## 📝 Batch Import

For batch import (multiple archives/folders):

1. Click **"Add to Batch"**
2. **Type multiple folder names** separated by spaces in the file name field
3. Or select multiple `.zip`/`.7z` files normally
4. Press **Enter**

**Example:**
```
File name: user1.wizz user2.wizz backup.zip
           ↑ All three will be added
```

---

## 🐛 Known Limitations

1. **Windows Forms Limitation:** 
   - The `FolderBrowserDialog` doesn't allow entering `.wizz` folders in the tree view
   - **Workaround:** Use the file dialog and type the name

2. **File Dialog Behavior:**
   - Typing a folder name and pressing Enter is required
   - Double-clicking won't work for folders with file extensions

3. **Placeholder Text:**
   - The "Select Folder or File" text might appear in French/German depending on Windows language
   - Detection handles both: `"Select Folder or File"` and `"Sélectionner dossier ou fichier"`

---

## 🎬 Step-by-Step Example

**Scenario:** You want to import `C:\Downloads\marwane.elarrass.wizz`

1. **Open OpenWizz** → Go to **Import** tab
2. Click **"Browse"** button
3. Navigate to `C:\Downloads` in the dialog
4. In the **"File name"** box, type: `marwane.elarrass.wizz`
5. Press **Enter** or click **"Open"**
6. ✅ Archive Path now shows: `C:\Downloads\marwane.elarrass.wizz`
7. Configure import settings and click **"Import Now"**

---

## 🔗 Related Issues

- **Issue #1:** Race condition in ACL setting → [Fixed](../GPSVC_Error_Fixes.md)
- **Issue #2:** Loaded registry hives → [Fixed](../GPSVC_Error_Fixes.md)
- **Issue #3:** Wrong TrusteeType for SYSTEM → [Fixed](../GPSVC_Error_Fixes.md)
- **Issue #4:** No GPSVC verification → [Fixed](../GPSVC_Error_Fixes.md)

---

**Questions?** Check the [OpenWizz Wiki](https://github.com/yourusername/OpenWizz/wiki) or open an issue on GitHub.
