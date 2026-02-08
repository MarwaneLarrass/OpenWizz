# Quick Start Guide - OpenWizz with vcpkg

## New Developer Setup (5 minutes)

```powershell
# 1. Clone the repository
git clone https://github.com/Sartome/OpenWizz
cd OpenWizz

# 2. Run setup (installs vcpkg, zstd, and builds)
.\setup-build.ps1

# 3. Open in Visual Studio
OpenWizz.sln
```

That's it! You're ready to develop.

## Common Commands

### Build
```powershell
# From Visual Studio: Just press F7 or Build → Build Solution

# From command line:
msbuild OpenWizz.sln /p:Configuration=Debug /p:Platform=x64
```

### Clean Build
```powershell
# Clean and rebuild
msbuild OpenWizz.sln /t:Clean,Build /p:Configuration=Release /p:Platform=x64
```

### Update Dependencies
```powershell
# Update zstd or other packages
.\vcpkg\vcpkg.exe update
.\vcpkg\vcpkg.exe upgrade
```

### Verify Setup
```powershell
# Check vcpkg
.\vcpkg\vcpkg.exe version

# List installed packages
.\vcpkg\vcpkg.exe list

# Check build output
Get-Item "ui\bin\Debug\net10.0-windows10.0.17763.0\win-x64\OpenWizz.dll"
```

## Build Configurations

| Configuration | Platform | Output |
|---------------|----------|--------|
| Debug | x64 | `ui\bin\Debug\...\OpenWizz.dll` |
| Release | x64 | `ui\bin\Release\...\OpenWizz.dll` |

## Project Structure

```
OpenWizz/
├── lib/                  # Core static library (.lib)
├── dll/                  # Native DLL project
├── ui/                   # .NET 10 UI application
├── main/                 # Source files
│   ├── header/          # Header files
│   └── src/             # Implementation files
├── vcpkg/               # vcpkg tool
├── vcpkg_installed/     # Dependencies (zstd, etc.)
└── setupx64/            # WiX installer projects
```

## Troubleshooting

### "vcpkg not found"
```powershell
.\install-vcpkg.ps1
```

### "zstd.lib not found"
```powershell
.\vcpkg\vcpkg.exe install --triplet x64-windows-static
```

### Build fails
```powershell
# Clean and rebuild
msbuild OpenWizz.sln /t:Clean
.\setup-build.ps1
```

### Visual Studio can't find dependencies
```powershell
# Re-integrate vcpkg
.\vcpkg\vcpkg.exe integrate install
```

## What's Different from Old Setup?

| Old Way | New Way (vcpkg) |
|---------|-----------------|
| Manual download zstd | `.\setup-build.ps1` |
| Clone and build source | vcpkg handles it |
| Copy files manually | Automatic integration |
| 5-10 minute setup | 2-3 minute setup |
| Error-prone | Automated |

## Key Files

- **vcpkg.json** - Defines dependencies
- **Directory.Build.props** - Enables vcpkg
- **setup-build.ps1** - Setup script
- **install-vcpkg.ps1** - vcpkg installer

## Need Help?

- Check `BUILD_FIX_COMPLETE.md` for detailed info
- Check `VCPKG_MIGRATION.md` for migration details
- Check `..\setupx64\INSTALLER_GUIDE.md` for installer info
- GitHub Issues: https://github.com/Sartome/OpenWizz/issues

---

**TL;DR**: Run `.\setup-build.ps1` and you're done!
