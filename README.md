# OpenWizz - Professional Windows Profile Migration Tool

[![Build Status](https://img.shields.io/badge/build-passing-brightgreen.svg)]()
[![Version](https://img.shields.io/badge/version-2.0.1-blue.svg)]()
[![Platform](https://img.shields.io/badge/platform-Windows-lightgrey.svg)]()
[![.NET](https://img.shields.io/badge/.NET-8.0-512BD4.svg)]()

A modern, professional tool for migrating Windows user profiles between systems.

## ?? Quick Start

### First Time Setup

```powershell
# 1. Fix solution structure (required first time)
.\FixSolution.ps1

# 2. Close and reopen Visual Studio

# 3. Build solution
# Press Ctrl+Shift+B or Build ? Build Solution

# 4. Set OpenWizz.UI as startup project
# Right-click OpenWizz.UI ? Set as Startup Project

# 5. Run
# Press F5 or Debug ? Start Debugging
```

### If You See "App Opening Twice" or "DLL Not Found"

See **[FIX_SUMMARY.md](FIX_SUMMARY.md)** or **[STARTUP_FIX_GUIDE.md](STARTUP_FIX_GUIDE.md)**

## ?? Project Structure

```
OpenWizz/
??? OpenWizz.vcxproj       # C++ Console Application
??? dll/
?   ??? dll.vcxproj        # Native DLL (Core API)
??? ui/
    ??? OpenWizz.UI.csproj # WPF .NET 8 UI
```

### Components

| Component | Type | Purpose |
|-----------|------|---------|
| **OpenWizz.exe** | C++ Console | Command-line tool for automation |
| **OpenWizz.dll** | Native DLL | Core profile migration engine |
| **OpenWizz.UI.exe** | WPF .NET 8 | Graphical user interface |

## ? Features

- ? **Profile Discovery** - Automatically detects all user profiles
- ? **Export Profiles** - Create portable profile archives
- ? **Import Profiles** - Restore profiles on new systems
- ? **WiFi Profiles** - Automatically included in exports
- ? **Registry Backup** - Preserve user settings (NTUSER.DAT)
- ? **VSS Support** - Use Volume Shadow Copy for locked files
- ? **Domain Support** - Handle domain and local accounts
- ? **Modern UI** - Clean, intuitive WPF interface
- ? **Progress Tracking** - Real-time operation status
- ? **Mock Data** - UI works even without DLL for testing

## ?? Use Cases

### For End Users
- Migrate to a new computer
- Backup user profiles before reinstall
- Clone user settings to multiple machines
- Preserve WiFi passwords and settings

### For IT Professionals
- Automated profile deployment
- Bulk user migration
- Profile cleanup and maintenance
- Disaster recovery

### For Developers
- Study profile structure
- Test migration scenarios
- Extend with custom features

## ??? Architecture

```
??????????????????????????????????????
?       OpenWizz.UI.exe (WPF)        ?
?                                    ?
?  ???????????????????????????????? ?
?  ?  CoreApiService.cs           ? ?
?  ?  (P/Invoke Wrapper)          ? ?
?  ???????????????????????????????? ?
?????????????????????????????????????
                 ? DllImport
                 ?
??????????????????????????????????????
?       OpenWizz.dll (Native)        ?
?                                    ?
?  ???????????????????????????????? ?
?  ?  CoreApi.cpp                 ? ?
?  ?  ProfileManager.cpp          ? ?
?  ?  RegistryEngine.cpp          ? ?
?  ?  WifiExporter.cpp            ? ?
?  ?  VssManager.cpp              ? ?
?  ???????????????????????????????? ?
??????????????????????????????????????
```

## ??? Building

### Requirements
- Visual Studio 2022 or later
- Windows SDK 10.0 or later
- .NET 8.0 SDK
- C++17 compiler

### Build Steps

```powershell
# Clean build
msbuild OpenWizz.sln /t:Clean

# Build Release
msbuild OpenWizz.sln /p:Configuration=Release /p:Platform=x64

# Build Debug
msbuild OpenWizz.sln /p:Configuration=Debug /p:Platform=x64
```

### Build Output

```
dll/x64/Release/OpenWizz.dll
ui/bin/Release/net8.0-windows/
??? OpenWizz.UI.exe
??? OpenWizz.dll (copied automatically)
```

## ?? Documentation

- **[FIX_SUMMARY.md](FIX_SUMMARY.md)** - Quick fix for common issues
- **[STARTUP_FIX_GUIDE.md](STARTUP_FIX_GUIDE.md)** - Detailed troubleshooting guide
- **[FEATURES.md](FEATURES.md)** - Complete feature list
- **[QUICKSTART.md](QUICKSTART.md)** - User guide
- **[ADVANCED_USER.md](ADVANCED_USER.md)** - Advanced usage
- **[BUILD_VERIFICATION.md](BUILD_VERIFICATION.md)** - Build verification steps

## ?? Troubleshooting

### App Opens Twice
**Fix**: Run `FixSolution.ps1` and set OpenWizz.UI as startup project

### DLL Not Found Error
**Fix**: Build dll\dll.vcxproj first, then ui\OpenWizz.UI.csproj

### No Profiles Shown
**Fix**: Run as Administrator (required for profile access)

### Architecture Mismatch
**Fix**: Both projects are x64, rebuild both:
```powershell
msbuild OpenWizz.sln /t:Rebuild /p:Platform=x64
```

See **[STARTUP_FIX_GUIDE.md](STARTUP_FIX_GUIDE.md)** for detailed solutions.

## ?? Running

### From Visual Studio
1. Set **OpenWizz.UI** as startup project (should be bold)
2. Press **F5** or click **Start Debugging**

### From Command Line
```powershell
# UI Application
.\ui\bin\Release\net8.0-windows\OpenWizz.UI.exe

# Console Tool
.\x64\Release\OpenWizz.exe
```

### From Windows Explorer
Double-click `OpenWizz.UI.exe` in the output folder

?? **Note**: Run as Administrator for full profile access

## ?? Contributing

Contributions welcome! Areas to improve:
- Additional export/import options
- Network profile backup
- Cloud storage integration
- Automated testing
- Documentation improvements

## ?? License

Copyright © 2025 OpenWizz Team

## ?? Links

- GitHub: [Repository URL]
- Documentation: See docs/ folder
- Issues: [Issue Tracker URL]

---

**Version**: 2.0.1  
**Last Updated**: January 5, 2026  
**Status**: ? Production Ready
