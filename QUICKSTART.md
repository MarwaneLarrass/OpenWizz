# Quick Start Guide - OpenWizz with vcpkg

## New Developer Setup (5 minutes)

```powershell
# 1. Clone the repository
git clone https://github.com/Sartome/OpenWizz
cd OpenWizz

# 2. Run setup (installs vcpkg, MSBuild integration, NuGet packages)
.\setup.ps1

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

# Check managed UI build output
Get-Item "src\dotnet\OpenWizz.UI\bin\x64\Debug\net10.0-windows10.0.17763.0\OpenWizz.UI.exe"
```

## Build Configurations

| Configuration | Platform | Output |
|---------------|----------|--------|
| Debug | x64 | `ui\bin\Debug\...\OpenWizz.dll` |
| Release | x64 | `ui\bin\Release\...\OpenWizz.dll` |

## Project Structure

```
OpenWizz/
├── src/native/lib/       # Core static library (C++)
├── src/native/app/       # CLI executable (C++)
├── src/native/dll/       # DLL P/Invoke exports (C++)
├── src/dotnet/           # WPF UI (.NET 10)
├── tests/native/         # C++ tests
├── tests/dotnet/         # xUnit tests
├── scripts/              # Build & utility scripts
├── vcpkg/                # vcpkg tool (cloned by setup.ps1)
├── vcpkg_installed/      # Compiled dependencies (zstd)
└── OpenWizz.sln          # Visual Studio solution
```

## Troubleshooting

### "vcpkg not found"
```powershell
.\setup.ps1
```

### "zstd.lib not found"
```powershell
.\vcpkg\vcpkg.exe install --triplet x64-windows-static
```

### Build fails
```powershell
# Clean and rebuild
msbuild OpenWizz.sln /t:Clean
.\setup.ps1 -Force
```

### Visual Studio can't find dependencies
```powershell
# Re-integrate vcpkg
.\vcpkg\vcpkg.exe integrate install
```

## What's Different from Old Setup?

| Old Way | New Way (vcpkg) |
|---------|-----------------|
| Manual download zstd | `.\setup.ps1` |
| Clone and build source | vcpkg handles it |
| Copy files manually | Automatic integration |
| 5-10 minute setup | 2-3 minute setup |
| Error-prone | Automated |

## Key Files

- **vcpkg.json** - Defines dependencies
- **Directory.Build.props** - Enables vcpkg
- **setup.ps1** - Setup script
- **OpenWizz.sln** - Main solution entry point

## Need Help?

- Check `BUILD_FIX_COMPLETE.md` for detailed info
- Check `VCPKG_MIGRATION.md` for migration details
- Check `..\setupx64\INSTALLER_GUIDE.md` for installer info
- GitHub Issues: https://github.com/Sartome/OpenWizz/issues

---

**TL;DR**: Run `.\setup.ps1` and you're done!
