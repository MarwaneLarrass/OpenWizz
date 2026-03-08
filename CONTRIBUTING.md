# Contributing to OpenWizz

Thank you for your interest in contributing to OpenWizz! This document provides guidelines to make the process smooth.

## Getting Started

1. **Fork** the repository on GitHub
2. **Clone** your fork locally
3. **Create a branch** for your feature or fix: `git checkout -b feature/my-feature`
4. **Build** the project (see [README.md](README.md))
5. **Make your changes** and test them
6. **Commit** with a clear message
7. **Push** to your fork and open a **Pull Request**

## Project Structure

```
src/native/      # C++ code (core engine, DLL, CLI)
src/dotnet/      # C# / .NET code (WPF UI)
tests/native/    # C++ tests (TestRunner)
tests/dotnet/    # C# xUnit tests
docs/            # Documentation
scripts/         # Build & utility scripts
```

## Development Environment

- **Visual Studio 2022** (v17.8+)
- **C++ Desktop workload** with MSVC v145 toolset
- **.NET 10 SDK**
- **vcpkg** for native dependencies

## Build

```powershell
# Build everything
msbuild OpenWizz.sln /p:Configuration=Release /p:Platform=x64 /m

# Build .NET UI only
dotnet build src/dotnet/OpenWizz.UI/OpenWizz.UI.csproj -c Release

# Run tests
.\scripts\RunAllTests.ps1
```

## Code Style

### C++ (Native)
- Use `.hpp` for headers, `.cpp` for implementation
- Headers go in `src/native/include/`
- Follow existing naming conventions (PascalCase for types, camelCase for locals)
- Use precompiled headers (`pch.h`) in project-specific code

### C# (.NET)
- Follow standard .NET naming conventions
- Use nullable reference types (`#nullable enable`)
- Use `ImplicitUsings`

## Pull Request Guidelines

- Keep PRs focused on a single feature or fix
- Include tests for new functionality
- Ensure all existing tests pass
- Update documentation if applicable
- Reference related issues in your PR description

## Reporting Issues

- Use GitHub Issues
- Include reproduction steps
- Specify your Windows version, VS version, and architecture (x64/x86)

## License

By contributing, you agree that your contributions will be licensed under the same license as the project (see [LICENSE](LICENSE)).
