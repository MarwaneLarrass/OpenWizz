// ============================================================================
// StartupDiagnosticService.cs
// Comprehensive startup diagnostics to detect errors, missing DLLs, translations, etc.
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading.Tasks;
using System.Windows;
using OpenWizz.UI.Resources;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Diagnostic issue severity levels
    /// </summary>
    public enum DiagnosticSeverity
    {
        Info,
        Warning,
        Error,
        Critical
    }

    /// <summary>
    /// Represents a diagnostic issue found during startup
    /// </summary>
    public class DiagnosticIssue
    {
        public DiagnosticSeverity Severity { get; set; }
        public string Category { get; set; } = string.Empty;
        public string Title { get; set; } = string.Empty;
        public string Description { get; set; } = string.Empty;
        public string? SuggestedFix { get; set; }
        public Exception? Exception { get; set; }
        public DateTime DetectedAt { get; set; } = DateTime.Now;

        public override string ToString()
        {
            var sb = new StringBuilder();
            sb.AppendLine($"[{Severity}] {Category}: {Title}");
            sb.AppendLine($"  {Description}");
            if (!string.IsNullOrEmpty(SuggestedFix))
                sb.AppendLine($"  Fix: {SuggestedFix}");
            if (Exception != null)
                sb.AppendLine($"  Exception: {Exception.Message}");
            return sb.ToString();
        }
    }

    /// <summary>
    /// Comprehensive diagnostic results
    /// </summary>
    public class DiagnosticReport
    {
        public List<DiagnosticIssue> Issues { get; } = new();
        public DateTime RunAt { get; set; } = DateTime.Now;
        public TimeSpan Duration { get; set; }
        
        public bool HasCriticalIssues => Issues.Any(i => i.Severity == DiagnosticSeverity.Critical);
        public bool HasErrors => Issues.Any(i => i.Severity == DiagnosticSeverity.Error);
        public bool HasWarnings => Issues.Any(i => i.Severity == DiagnosticSeverity.Warning);
        public bool IsHealthy => !HasCriticalIssues && !HasErrors;

        public int GetCriticalCount() => Issues.Count(i => i.Severity == DiagnosticSeverity.Critical);
        public int GetErrorCount() => Issues.Count(i => i.Severity == DiagnosticSeverity.Error);
        public int GetWarningCount() => Issues.Count(i => i.Severity == DiagnosticSeverity.Warning);
        public int GetInfoCount() => Issues.Count(i => i.Severity == DiagnosticSeverity.Info);

        public string GetSummary()
        {
            var critical = GetCriticalCount();
            var errors = GetErrorCount();
            var warnings = GetWarningCount();
            var info = GetInfoCount();

            return $"Diagnostics: {critical} Critical, {errors} Errors, {warnings} Warnings, {info} Info";
        }

        public override string ToString()
        {
            var sb = new StringBuilder();
            sb.AppendLine($"=== OpenWizz Diagnostic Report ===");
            sb.AppendLine($"Run at: {RunAt:yyyy-MM-dd HH:mm:ss}");
            sb.AppendLine($"Duration: {Duration.TotalMilliseconds:F0}ms");
            sb.AppendLine($"Summary: {GetSummary()}");
            sb.AppendLine();
            
            foreach (var issue in Issues.OrderByDescending(i => i.Severity))
            {
                sb.AppendLine(issue.ToString());
                sb.AppendLine();
            }
            
            return sb.ToString();
        }
    }

    /// <summary>
    /// Comprehensive startup diagnostic service
    /// Checks for DLL loading issues, missing translations, runtime errors, and more
    /// </summary>
    public class StartupDiagnosticService
    {
        private const string NativeDllName = "OpenWizz.dll";
        private readonly List<DiagnosticIssue> _issues = new();

        /// <summary>
        /// Run comprehensive diagnostics
        /// HYBRID APPROACH: C++ early checks + C# managed checks
        /// </summary>
        public async Task<DiagnosticReport> RunDiagnosticsAsync(Action<string>? progressCallback = null)
        {
            var stopwatch = Stopwatch.StartNew();
            _issues.Clear();

            try
            {
                // ============================================================
                // PHASE 1: C++ Early Diagnostics (Pre-.NET System Checks)
                // ============================================================
                progressCallback?.Invoke("Running early system diagnostics (C++)...");
                
                DiagnosticReport? earlyReport = null;
                try
                {
                    earlyReport = await Task.Run(() => EarlyDiagnosticsInterop.RunEarlyDiagnosticsManaged());
                    
                    if (earlyReport != null)
                    {
                        // Merge C++ diagnostic results
                        foreach (var issue in earlyReport.Issues)
                        {
                            _issues.Add(issue);
                        }
                        
                        // Log early diagnostic duration
                        _issues.Add(new DiagnosticIssue
                        {
                            Severity = DiagnosticSeverity.Info,
                            Category = "Early Diagnostics",
                            Title = "C++ early diagnostics completed",
                            Description = $"Native system checks completed in {earlyReport.Duration.TotalMilliseconds:F0}ms. " +
                                        $"Found: {earlyReport.GetCriticalCount()} critical, {earlyReport.GetErrorCount()} errors, " +
                                        $"{earlyReport.GetWarningCount()} warnings."
                        });
                        
                        // If there are critical early failures, consider stopping
                        if (earlyReport.HasCriticalIssues)
                        {
                            _issues.Add(new DiagnosticIssue
                            {
                                Severity = DiagnosticSeverity.Warning,
                                Category = "Early Diagnostics",
                                Title = "Critical system issues detected",
                                Description = "C++ early diagnostics detected critical system issues that may prevent proper operation."
                            });
                        }
                    }
                }
                catch (Exception ex)
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Warning,
                        Category = "Early Diagnostics",
                        Title = "C++ early diagnostics unavailable",
                        Description = $"Native early diagnostics could not run: {ex.Message}. Continuing with managed diagnostics only.",
                        Exception = ex
                    });
                }

                // ============================================================
                // PHASE 2: C# Managed Diagnostics (.NET-Specific Checks)
                // ============================================================
                
                // 1. Check Native DLL (C# verification for completeness)
                progressCallback?.Invoke("Verifying native DLL exports...");
                await Task.Run(() => CheckNativeDllExports());

                // 2. Check Managed Dependencies
                progressCallback?.Invoke("Checking managed dependencies...");
                await Task.Run(() => CheckManagedDependencies());

                // 3. Check Localization Resources
                progressCallback?.Invoke("Checking translations...");
                await Task.Run(() => CheckLocalizationResources());

                // 4. Check File System Permissions
                progressCallback?.Invoke("Checking file system permissions...");
                await Task.Run(() => CheckFileSystemPermissions());

                // 5. Check Runtime Environment
                progressCallback?.Invoke("Checking runtime environment...");
                await Task.Run(() => CheckRuntimeEnvironment());

                // 6. Check Configuration Files
                progressCallback?.Invoke("Checking configuration...");
                await Task.Run(() => CheckConfiguration());

                // 7. Test Native Interop
                progressCallback?.Invoke("Testing native interop...");
                await Task.Run(() => TestNativeInterop());
            }
            catch (Exception ex)
            {
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Critical,
                    Category = "Diagnostics",
                    Title = "Diagnostic scan failed",
                    Description = $"The diagnostic scan itself encountered an error: {ex.Message}",
                    Exception = ex
                });
            }

            stopwatch.Stop();

            var report = new DiagnosticReport
            {
                Duration = stopwatch.Elapsed
            };
            
            // Add all issues to the report
            foreach (var issue in _issues)
            {
                report.Issues.Add(issue);
            }
            
            return report;
        }

        #region Native DLL Checks

        [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        private static extern IntPtr LoadLibraryEx(string lpFileName, IntPtr hFile, uint dwFlags);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern bool FreeLibrary(IntPtr hModule);

        [DllImport("kernel32.dll", CharSet = CharSet.Ansi, SetLastError = true)]
        private static extern IntPtr GetProcAddress(IntPtr hModule, string lpProcName);

        private const uint LOAD_LIBRARY_AS_DATAFILE = 0x00000002;
        private const uint LOAD_WITH_ALTERED_SEARCH_PATH = 0x00000008;

        private void CheckNativeDllExports()
        {
            var baseDir = AppDomain.CurrentDomain.BaseDirectory;
            var dllPath = Path.Combine(baseDir, NativeDllName);

            // Note: File existence and loadability are already checked by C++ early diagnostics
            // This method focuses on verifying exported function availability from C# perspective
            
            if (!File.Exists(dllPath))
            {
                // If we got here, C++ diagnostics might have passed but the DLL disappeared
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Critical,
                    Category = "Native DLL",
                    Title = $"{NativeDllName} not found",
                    Description = $"The native DLL '{NativeDllName}' was not found in the application directory: {baseDir}",
                    SuggestedFix = "Reinstall the application or ensure the DLL is in the application directory."
                });
                return;
            }

            // Try to load the DLL and check exported functions
            IntPtr hModule = IntPtr.Zero;
            try
            {
                hModule = LoadLibraryEx(dllPath, IntPtr.Zero, LOAD_WITH_ALTERED_SEARCH_PATH);
                if (hModule == IntPtr.Zero)
                {
                    int errorCode = Marshal.GetLastWin32Error();
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Critical,
                        Category = "Native DLL",
                        Title = "Failed to load native DLL from managed code",
                        Description = $"Could not load '{NativeDllName}' from C#. Win32 Error: {errorCode}.",
                        SuggestedFix = "This may indicate a P/Invoke configuration issue. Check if the DLL is blocked or corrupted."
                    });
                    return;
                }

                // Check for critical exported functions (from C# perspective)
                string[] criticalFunctions = new[]
                {
                    "InitializeCrashHandler",
                    "ProfileMgmt_IsAvailable",
                    "ProfileMgmt_EnumerateProfiles"
                };

                // Early diagnostics functions are supplementary — report as warnings if missing
                string[] optionalFunctions = new[]
                {
                    "RunEarlyDiagnostics",
                    "FreeDiagnosticReport"
                };

                bool allExportsFound = true;
                foreach (var funcName in criticalFunctions)
                {
                    var funcPtr = GetProcAddress(hModule, funcName);
                    if (funcPtr == IntPtr.Zero)
                    {
                        allExportsFound = false;
                        _issues.Add(new DiagnosticIssue
                        {
                            Severity = DiagnosticSeverity.Error,
                            Category = "Native DLL",
                            Title = $"Missing exported function: {funcName}",
                            Description = $"The DLL is missing the required function '{funcName}'. The DLL may be outdated or corrupted.",
                            SuggestedFix = "Reinstall the application to get the correct version of the DLL."
                        });
                    }
                }

                foreach (var funcName in optionalFunctions)
                {
                    var funcPtr = GetProcAddress(hModule, funcName);
                    if (funcPtr == IntPtr.Zero)
                    {
                        _issues.Add(new DiagnosticIssue
                        {
                            Severity = DiagnosticSeverity.Warning,
                            Category = "Native DLL",
                            Title = $"Optional function not found: {funcName}",
                            Description = $"The DLL does not export optional function '{funcName}'. Some supplementary features may be unavailable.",
                            SuggestedFix = "Rebuild the native DLL to include early diagnostics support."
                        });
                    }
                }

                if (allExportsFound)
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Info,
                        Category = "Native DLL",
                        Title = "All native DLL exports verified",
                        Description = $"{NativeDllName} exports all required functions for C# interop."
                    });
                }
            }
            catch (Exception ex)
            {
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Critical,
                    Category = "Native DLL",
                    Title = "Exception while checking native DLL exports",
                    Description = $"An exception occurred: {ex.Message}",
                    Exception = ex
                });
            }
            finally
            {
                if (hModule != IntPtr.Zero)
                {
                    FreeLibrary(hModule);
                }
            }
        }

        #endregion

        #region Managed Dependencies Checks

        private void CheckManagedDependencies()
        {
            try
            {
                // Check for critical assemblies
                string[] criticalAssemblies = new[]
                {
                    "PresentationFramework",
                    "PresentationCore",
                    "WindowsBase",
                    "System.Windows.Forms"
                };

                foreach (var assemblyName in criticalAssemblies)
                {
                    try
                    {
                        Assembly.Load(assemblyName);
                    }
                    catch (Exception ex)
                    {
                        _issues.Add(new DiagnosticIssue
                        {
                            Severity = DiagnosticSeverity.Critical,
                            Category = "Managed Dependencies",
                            Title = $"Missing assembly: {assemblyName}",
                            Description = $"Required assembly '{assemblyName}' could not be loaded: {ex.Message}",
                            Exception = ex,
                            SuggestedFix = "Ensure .NET 10 Desktop Runtime is installed."
                        });
                    }
                }

                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Info,
                    Category = "Managed Dependencies",
                    Title = "All critical assemblies loaded",
                    Description = "All required .NET assemblies are available."
                });
            }
            catch (Exception ex)
            {
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Error,
                    Category = "Managed Dependencies",
                    Title = "Error checking managed dependencies",
                    Description = ex.Message,
                    Exception = ex
                });
            }
        }

        #endregion

        #region Localization Checks

        private void CheckLocalizationResources()
        {
            try
            {
                var locManager = LocalizationManager.Instance;
                var currentCulture = locManager.CurrentCulture;

                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Info,
                    Category = "Localization",
                    Title = "Current language",
                    Description = $"Application is using language: {currentCulture.DisplayName} ({currentCulture.Name})"
                });

                // Check for missing translations
                var missingKeys = new List<string>();
                
                // Test critical keys
                string[] criticalKeys = new[]
                {
                    "Shared.App_Title",
                    "Shared.Common_Error",
                    "Shared.Common_OK",
                    "Shared.Common_Cancel",
                    "Import.Header",
                    "Export.Header",
                    "Profiles.Header"
                };

                foreach (var key in criticalKeys)
                {
                    var value = locManager[key];
                    if (value.StartsWith("[") && value.Contains("Missing"))
                    {
                        missingKeys.Add(key);
                    }
                }

                if (missingKeys.Any())
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Warning,
                        Category = "Localization",
                        Title = $"Missing translations for {currentCulture.Name}",
                        Description = $"The following keys are missing translations: {string.Join(", ", missingKeys)}",
                        SuggestedFix = "The application will use English fallback for these keys."
                    });
                }
                else
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Info,
                        Category = "Localization",
                        Title = "All critical translations available",
                        Description = $"All critical translation keys are available for {currentCulture.DisplayName}"
                    });
                }
            }
            catch (Exception ex)
            {
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Error,
                    Category = "Localization",
                    Title = "Error checking localization resources",
                    Description = ex.Message,
                    Exception = ex
                });
            }
        }

        #endregion

        #region File System Checks

        private void CheckFileSystemPermissions()
        {
            try
            {
                var baseDir = AppDomain.CurrentDomain.BaseDirectory;

                // Check read permissions
                try
                {
                    Directory.GetFiles(baseDir);
                }
                catch (UnauthorizedAccessException)
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Error,
                        Category = "File System",
                        Title = "No read access to application directory",
                        Description = $"The application cannot read files in its own directory: {baseDir}",
                        SuggestedFix = "Run the application as administrator or adjust folder permissions."
                    });
                }

                // Check write permissions to AppData
                var appDataPath = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    "OpenWizz"
                );

                try
                {
                    Directory.CreateDirectory(appDataPath);
                    var testFile = Path.Combine(appDataPath, ".test");
                    File.WriteAllText(testFile, "test");
                    File.Delete(testFile);
                }
                catch (Exception ex)
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Warning,
                        Category = "File System",
                        Title = "No write access to AppData",
                        Description = $"Cannot write to AppData folder: {appDataPath}. Error: {ex.Message}",
                        SuggestedFix = "Settings and logs may not be saved properly."
                    });
                }
            }
            catch (Exception ex)
            {
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Error,
                    Category = "File System",
                    Title = "Error checking file system permissions",
                    Description = ex.Message,
                    Exception = ex
                });
            }
        }

        #endregion

        #region Runtime Environment Checks

        private void CheckRuntimeEnvironment()
        {
            try
            {
                // Check .NET version
                var framework = System.Runtime.InteropServices.RuntimeInformation.FrameworkDescription;
                var runtimeVersion = Environment.Version;

                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Info,
                    Category = "Runtime",
                    Title = ".NET Runtime version",
                    Description = $"{framework}, Version: {runtimeVersion}"
                });

                // Check if running as 64-bit
                if (!Environment.Is64BitProcess)
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Critical,
                        Category = "Runtime",
                        Title = "Application is not running as 64-bit",
                        Description = "OpenWizz requires a 64-bit process. The application is currently running as 32-bit.",
                        SuggestedFix = "Ensure you're running the x64 version of the application."
                    });
                }

                // Check OS version
                var osVersion = Environment.OSVersion;
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Info,
                    Category = "Runtime",
                    Title = "Operating System",
                    Description = $"{osVersion.VersionString} (64-bit: {Environment.Is64BitOperatingSystem})"
                });

                // Check if Windows 10/11
                if (osVersion.Version.Major < 10)
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Warning,
                        Category = "Runtime",
                        Title = "Unsupported Windows version",
                        Description = $"OpenWizz is designed for Windows 10/11. Current version: {osVersion.Version}",
                        SuggestedFix = "Some features may not work correctly on older Windows versions."
                    });
                }
            }
            catch (Exception ex)
            {
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Error,
                    Category = "Runtime",
                    Title = "Error checking runtime environment",
                    Description = ex.Message,
                    Exception = ex
                });
            }
        }

        #endregion

        #region System Requirements Checks

        private void CheckSystemRequirements()
        {
            try
            {
                // Check available memory
                var gcMemoryInfo = GC.GetGCMemoryInfo();
                var totalMemoryMB = gcMemoryInfo.TotalAvailableMemoryBytes / 1024 / 1024;

                if (totalMemoryMB < 2048) // Less than 2GB
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Warning,
                        Category = "System Requirements",
                        Title = "Low available memory",
                        Description = $"Available memory: {totalMemoryMB:N0} MB. OpenWizz recommends at least 2GB of RAM.",
                        SuggestedFix = "Close other applications to free up memory."
                    });
                }

                // Check disk space on system drive
                var systemDrive = Path.GetPathRoot(Environment.SystemDirectory);
                if (systemDrive != null)
                {
                    var driveInfo = new DriveInfo(systemDrive);
                    var freeSpaceGB = driveInfo.AvailableFreeSpace / 1024 / 1024 / 1024;

                    if (freeSpaceGB < 5) // Less than 5GB free
                    {
                        _issues.Add(new DiagnosticIssue
                        {
                            Severity = DiagnosticSeverity.Warning,
                            Category = "System Requirements",
                            Title = "Low disk space",
                            Description = $"System drive {systemDrive} has only {freeSpaceGB:F1}GB free. OpenWizz requires adequate disk space for profile migrations.",
                            SuggestedFix = "Free up disk space before performing large profile migrations."
                        });
                    }
                }

                // Check processor count
                var processorCount = Environment.ProcessorCount;
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Info,
                    Category = "System Requirements",
                    Title = "Processor information",
                    Description = $"Logical processors: {processorCount}"
                });
            }
            catch (Exception ex)
            {
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Error,
                    Category = "System Requirements",
                    Title = "Error checking system requirements",
                    Description = ex.Message,
                    Exception = ex
                });
            }
        }

        #endregion

        #region Configuration Checks

        private void CheckConfiguration()
        {
            try
            {
                // Check if settings file exists and is readable
                var settingsPath = Helpers.AppSettings.SettingsPath;
                
                if (!File.Exists(settingsPath))
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Info,
                        Category = "Configuration",
                        Title = "Settings file not found",
                        Description = "No settings file exists yet. Default settings will be used.",
                        SuggestedFix = "Settings will be created on first save."
                    });
                }
                else
                {
                    try
                    {
                        var settings = Helpers.AppSettings.Load();
                        _issues.Add(new DiagnosticIssue
                        {
                            Severity = DiagnosticSeverity.Info,
                            Category = "Configuration",
                            Title = "Settings loaded successfully",
                            Description = $"Settings file: {settingsPath}"
                        });
                    }
                    catch (Exception ex)
                    {
                        _issues.Add(new DiagnosticIssue
                        {
                            Severity = DiagnosticSeverity.Warning,
                            Category = "Configuration",
                            Title = "Cannot load settings file",
                            Description = $"The settings file exists but cannot be read: {ex.Message}",
                            SuggestedFix = "The file may be corrupted. It will be recreated with defaults."
                        });
                    }
                }
            }
            catch (Exception ex)
            {
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Error,
                    Category = "Configuration",
                    Title = "Error checking configuration",
                    Description = ex.Message,
                    Exception = ex
                });
            }
        }

        #endregion

        #region Native Interop Tests

        private void TestNativeInterop()
        {
            try
            {
                // Try to call a simple native function to ensure interop works
                try
                {
                    // Test CrashHandler initialization (this is a simple call)
                    var result = TestNativeCall();
                    
                    if (result)
                    {
                        _issues.Add(new DiagnosticIssue
                        {
                            Severity = DiagnosticSeverity.Info,
                            Category = "Native Interop",
                            Title = "Native interop working",
                            Description = "Successfully called native functions. P/Invoke is working correctly."
                        });
                    }
                    else
                    {
                        _issues.Add(new DiagnosticIssue
                        {
                            Severity = DiagnosticSeverity.Warning,
                            Category = "Native Interop",
                            Title = "Native call returned failure",
                            Description = "Native function was called but returned a failure status."
                        });
                    }
                }
                catch (DllNotFoundException ex)
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Critical,
                        Category = "Native Interop",
                        Title = "Native DLL not found during interop",
                        Description = $"DLL not found when attempting P/Invoke: {ex.Message}",
                        Exception = ex,
                        SuggestedFix = "Ensure OpenWizz.dll is in the application directory."
                    });
                }
                catch (EntryPointNotFoundException ex)
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Error,
                        Category = "Native Interop",
                        Title = "Native function not found",
                        Description = $"Function entry point not found: {ex.Message}",
                        Exception = ex,
                        SuggestedFix = "The DLL version may be incorrect. Reinstall the application."
                    });
                }
                catch (Exception ex)
                {
                    _issues.Add(new DiagnosticIssue
                    {
                        Severity = DiagnosticSeverity.Error,
                        Category = "Native Interop",
                        Title = "Error testing native interop",
                        Description = ex.Message,
                        Exception = ex
                    });
                }
            }
            catch (Exception ex)
            {
                _issues.Add(new DiagnosticIssue
                {
                    Severity = DiagnosticSeverity.Error,
                    Category = "Native Interop",
                    Title = "Exception during interop test",
                    Description = ex.Message,
                    Exception = ex
                });
            }
        }

        [DllImport("OpenWizz.dll", CallingConvention = CallingConvention.StdCall)]
        private static extern bool InitializeCrashHandler(uint watchdogTimeoutMs);

        private bool TestNativeCall()
        {
            try
            {
                // Just test if we can call the function (with 0 to disable watchdog)
                return InitializeCrashHandler(0);
            }
            catch
            {
                return false;
            }
        }

        #endregion
    }
}
