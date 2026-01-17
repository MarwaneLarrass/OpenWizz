# OpenWizz

A modern Windows application for system profile management and file operations with VSS (Volume Shadow Copy Service) support.

## ?? Features

- **Profile Management**: Create, import, and export system configuration profiles
- **Advanced File Operations**: Copy files with integrity verification and VSS fallback
- **Multi-language Support**: Available in English, German, French, and Spanish
- **Modern UI**: Built with WPF and .NET 10
- **High Performance**: Optimized C++ core with C# UI layer

## ??? Architecture

OpenWizz is built using a hybrid architecture:

- **Core Library** (`OpenWizz.Core`): High-performance C++ library handling file operations, VSS integration, and system-level operations
- **UI Application** (`OpenWizz.UI`): Modern WPF application built with .NET 10 providing user interface and workflow management
- **Native Interop**: Efficient C++/CLI exports bridging native and managed code

## ?? Requirements

- Windows 10/11 (version 1809 or later)
- .NET 10 Runtime
- Visual Studio 2022 or later (for development)
- Windows SDK 10.0.22621.0 or later

## ??? Building from Source

1. Clone the repository:
   ```bash
   git clone https://github.com/Sartome/OpenWizz.git
   cd OpenWizz
   ```

2. Open `OpenWizz.sln` in Visual Studio 2022

3. Restore NuGet packages and build the solution:
   - Build ? Build Solution (or press `Ctrl+Shift+B`)

4. Run the application:
   - Set `OpenWizz.UI` as the startup project
   - Press `F5` to run with debugging

## ?? Project Structure

`````n
OpenWizz/
+-- main/               # C++ core implementation
¦   +-- core/          # Core business logic
¦   +-- system/        # System-level operations (FileSystemCopier, VSS)
¦   +-- header/        # Public headers
+-- dll/               # Native exports for .NET interop
+-- ui/                # WPF UI application (.NET 10)
¦   +-- ViewModels/    # MVVM view models
¦   +-- Services/      # Application services
¦   +-- Models/        # Data models
¦   +-- Properties/    # Localized resources
+-- lib/               # Core library project
+-- scripts/           # Build and utility scripts
+-- docs/              # Documentation
`````


## ?? Documentation

Detailed documentation is available in the [`docs/`](./docs/) folder:

- [FileSystemCopier Refactoring Summary](./docs/FILESYSTEMCOPIER_REFACTORING_SUMMARY.md) - Details on the major code quality improvements
- [Performance Analysis](./docs/PERFORMANCE_ANALYSIS.md) - Performance benchmarks and optimization notes
- [Phase 1 Implementation Summary](./docs/PHASE1_IMPLEMENTATION_SUMMARY.md) - Initial development phase overview
- [Phase 1 Complete Summary](./docs/PHASE1_COMPLETE_SUMMARY.md) - Completed features and milestones
- [Refactoring Final Report](./docs/REFACTORING_FINAL_REPORT.md) - Comprehensive refactoring documentation
- [Bug Report and Recommendations](./docs/BUG_REPORT_AND_RECOMMENDATIONS.md) - Known issues and improvement suggestions
- [Unit Test Plan](./docs/UNIT_TEST_PLAN.md) - Testing strategy and test cases

## ?? Key Technologies

- **C++20**: Modern C++ features for core library
- **.NET 10**: Latest .NET framework for UI
- **WPF**: Windows Presentation Foundation for rich desktop UI
- **Win32 API**: Direct Windows API access for system operations
- **VSS**: Volume Shadow Copy Service integration
- **MVVM Pattern**: Clean separation of concerns in UI layer

## ?? Recent Improvements

The project has undergone significant refactoring to improve code quality:

- ? Resolved all critical SonarQube warnings
- ? Reduced cognitive complexity from 53 to <20
- ? Improved code maintainability and testability
- ? Modern C++20 features adoption
- ? Enhanced exception safety and error handling
- ? Better separation of concerns

See the [FileSystemCopier Refactoring Summary](./docs/FILESYSTEMCOPIER_REFACTORING_SUMMARY.md) for details.

## ?? Contributing

Contributions are welcome! Please feel free to submit a Pull Request.

1. Fork the repository
2. Create your feature branch (`git checkout -b feature/AmazingFeature`)
3. Commit your changes (`git commit -m 'Add some AmazingFeature'`)
4. Push to the branch (`git push origin feature/AmazingFeature`)
5. Open a Pull Request

## ?? License

This project is licensed under the **GNU General Public License v3.0 or later (GPL-3.0-or-later)**.

See the [LICENSE.txt](LICENSE.txt) file for the full license text.

### What this means:
- ? **Free to use** - Use OpenWizz for any purpose
- ? **Free to modify** - Change the source code to fit your needs
- ? **Free to distribute** - Share OpenWizz with others
- ? **Free to contribute** - Improvements benefit everyone
- ?? **Share alike** - Derivative works must also be GPL-3.0

### Quick Start: GPL-3 Compliance
All source files include proper GPL-3 license headers. See [QUICK_START_GPL3.md](QUICK_START_GPL3.md) for automated license header management.

## ?? Authors

- **Sartome** - [GitHub Profile](https://github.com/Sartome)

## ?? Links

- [Repository](https://github.com/Sartome/OpenWizz)
- [Issues](https://github.com/Sartome/OpenWizz/issues)

## ?? Support

If you encounter any issues or have questions, please file an issue on the [GitHub issue tracker](https://github.com/Sartome/OpenWizz/issues).

---

**Made with ?? for the Windows community**
