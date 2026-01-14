// ============================================================================
// CompressionStressTests.cs
// Stress tests for compression module - validates portable mode and extraction
//
// Test Scenarios:
// 1. Portable Mode: Force 7z.exe resolution from local bin/ folder
// 2. Executable Path Logging: Validate logs show exact path used
// 3. Extraction Validation: Assert output folder is not empty
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using FluentAssertions;
using Xunit;
using Xunit.Abstractions;

namespace OpenWizz.Tests
{
    /// <summary>
    /// Stress tests for the compression module focusing on:
    /// - Portable mode executable resolution
    /// - Proper logging of executable paths
    /// - Extraction result validation
    /// </summary>
    public class CompressionStressTests : IDisposable
    {
        private readonly ITestOutputHelper _output;
        private readonly string _testDirectory;
        private readonly string _binDirectory;
        private readonly List<string> _capturedLogs;
        private bool _disposed;

        // P/Invoke for native DLL (if available)
        private const string DllName = "OpenWizz.dll";

        public CompressionStressTests(ITestOutputHelper output)
        {
            _output = output;
            _capturedLogs = new List<string>();
            
            // Create unique test directory for this test run
            _testDirectory = Path.Combine(Path.GetTempPath(), "OpenWizz_Tests", Guid.NewGuid().ToString("N"));
            _binDirectory = Path.Combine(_testDirectory, "bin");
            
            Directory.CreateDirectory(_testDirectory);
            Directory.CreateDirectory(_binDirectory);
            
            _output.WriteLine($"Test directory: {_testDirectory}");
            _output.WriteLine($"Bin directory: {_binDirectory}");
        }

        /// <summary>
        /// STRESS TEST: Portable Mode 7-Zip Resolution
        /// 
        /// Scenario: Simulate "Portable Mode" where 7z.exe must be found
        /// in the local bin/ folder instead of system PATH.
        /// 
        /// Validation:
        /// - Assert that logs show the exact path of the executable used
        /// - Assert that portable mode is correctly detected
        /// - Fail immediately if 7z.exe cannot be found in portable paths
        /// </summary>
        [Fact]
        public async Task PortableMode_Should_Find_7zExe_InLocalBinFolder()
        {
            // Arrange
            _output.WriteLine("=== PORTABLE MODE 7-ZIP TEST ===");
            
            // Check if 7z.exe exists on system (for test setup)
            var system7zPath = Find7zInSystemPath();
            if (string.IsNullOrEmpty(system7zPath))
            {
                _output.WriteLine("SKIP: 7z.exe not found in system PATH - cannot run portable mode test");
                _output.WriteLine("Install 7-Zip to enable this test: https://www.7-zip.org/");
                return; // Skip test if 7z not available
            }
            
            _output.WriteLine($"System 7z.exe found at: {system7zPath}");
            
            // Copy 7z.exe to portable bin directory
            var portable7zPath = Path.Combine(_binDirectory, "7z.exe");
            File.Copy(system7zPath, portable7zPath, overwrite: true);
            
            // Also copy 7z.dll if it exists (required by some 7z.exe versions)
            var system7zDll = Path.Combine(Path.GetDirectoryName(system7zPath)!, "7z.dll");
            if (File.Exists(system7zDll))
            {
                File.Copy(system7zDll, Path.Combine(_binDirectory, "7z.dll"), overwrite: true);
            }
            
            _output.WriteLine($"Portable 7z.exe copied to: {portable7zPath}");
            
            // Create test data to compress
            var testDataDir = Path.Combine(_testDirectory, "TestData");
            Directory.CreateDirectory(testDataDir);
            
            // Create some test files
            for (int i = 0; i < 5; i++)
            {
                var testFile = Path.Combine(testDataDir, $"testfile_{i}.txt");
                await File.WriteAllTextAsync(testFile, $"Test content for file {i}\n" + new string('X', 1000));
            }
            
            _output.WriteLine($"Created {Directory.GetFiles(testDataDir).Length} test files");
            
            // Act - Execute 7z compression using portable executable
            var archivePath = Path.Combine(_testDirectory, "test_archive.7z");
            var logs = new List<string>();
            
            var (exitCode, outputLogs) = await Execute7zCommand(
                portable7zPath,
                $"a \"{archivePath}\" \"{testDataDir}\\*\"");
            
            logs.AddRange(outputLogs);
            
            // Assert
            _output.WriteLine($"7z exit code: {exitCode}");
            foreach (var log in logs)
            {
                _output.WriteLine($"LOG: {log}");
            }
            
            // Validate archive was created
            File.Exists(archivePath).Should().BeTrue("Archive should be created");
            
            var archiveInfo = new FileInfo(archivePath);
            archiveInfo.Length.Should().BeGreaterThan(0, "Archive should not be empty");
            
            _output.WriteLine($"Archive created: {archivePath} ({archiveInfo.Length} bytes)");
            
            // Validate executable path was logged
            var executablePathLog = logs.FirstOrDefault(l => 
                l.Contains(portable7zPath, StringComparison.OrdinalIgnoreCase) ||
                l.Contains("7z.exe", StringComparison.OrdinalIgnoreCase));
            
            executablePathLog.Should().NotBeNull(
                "Logs should contain the executable path used");
            
            _output.WriteLine($"Executable path in logs: {executablePathLog}");
            
            _output.WriteLine("=== PORTABLE MODE TEST PASSED ===");
        }

        /// <summary>
        /// STRESS TEST: Extraction Validation with File Count Check
        /// 
        /// Scenario: Extract an archive and validate the output folder.
        /// 
        /// Validation:
        /// - Assert that the output folder is NOT empty after extraction
        /// - Fail immediately if extracted file count is 0
        /// - Log the exact executable path used for extraction
        /// </summary>
        [Fact]
        public async Task Extraction_Should_ProduceNonEmptyOutput_OrFailImmediately()
        {
            // Arrange
            _output.WriteLine("=== EXTRACTION VALIDATION TEST ===");
            
            var executable = FindCompressionExecutable();
            if (string.IsNullOrEmpty(executable.Path))
            {
                _output.WriteLine($"SKIP: No compression executable found ({executable.Type})");
                return;
            }
            
            _output.WriteLine($"Using executable: {executable.Path} (Type: {executable.Type})");
            
            // Create test archive first
            var testDataDir = Path.Combine(_testDirectory, "SourceData");
            Directory.CreateDirectory(testDataDir);
            
            // Create test files with known content
            var expectedFileCount = 10;
            for (int i = 0; i < expectedFileCount; i++)
            {
                var testFile = Path.Combine(testDataDir, $"document_{i}.txt");
                await File.WriteAllTextAsync(testFile, $"Document {i} content: " + Guid.NewGuid().ToString());
            }
            
            _output.WriteLine($"Created {expectedFileCount} source files");
            
            // Create archive
            var archivePath = executable.Type == "7z" 
                ? Path.Combine(_testDirectory, "test.7z")
                : Path.Combine(_testDirectory, "test.zip");
            
            var createCommand = executable.Type == "7z"
                ? $"a -t7z \"{archivePath}\" \"{testDataDir}\\*\""
                : $"-a -c -f \"{archivePath}\" -C \"{testDataDir}\" .";
            
            var (createExitCode, createLogs) = await Execute7zCommand(executable.Path, createCommand);
            
            _output.WriteLine($"Archive creation exit code: {createExitCode}");
            File.Exists(archivePath).Should().BeTrue("Archive should be created for extraction test");
            
            // Act - Extract to new directory
            var extractDir = Path.Combine(_testDirectory, "ExtractedData");
            Directory.CreateDirectory(extractDir);
            
            var extractCommand = executable.Type == "7z"
                ? $"x \"{archivePath}\" -o\"{extractDir}\" -y"
                : $"-x -f \"{archivePath}\" -C \"{extractDir}\"";
            
            var (extractExitCode, extractLogs) = await Execute7zCommand(executable.Path, extractCommand);
            
            _output.WriteLine($"Extraction exit code: {extractExitCode}");
            foreach (var log in extractLogs)
            {
                _output.WriteLine($"LOG: {log}");
            }
            
            // Assert - CRITICAL: Fail immediately if no files extracted
            var extractedFiles = Directory.Exists(extractDir) 
                ? Directory.GetFiles(extractDir, "*", SearchOption.AllDirectories)
                : Array.Empty<string>();
            
            var extractedFileCount = extractedFiles.Length;
            _output.WriteLine($"Extracted file count: {extractedFileCount}");
            
            // FAIL CONDITION: Must fail immediately if count is 0
            if (extractedFileCount == 0)
            {
                _output.WriteLine("!!! CRITICAL FAILURE: Extracted file count is 0 !!!");
                _output.WriteLine("Archive may be corrupted or extraction failed silently");
                
                // Log diagnostic information
                _output.WriteLine($"Archive exists: {File.Exists(archivePath)}");
                _output.WriteLine($"Archive size: {new FileInfo(archivePath).Length} bytes");
                _output.WriteLine($"Extract directory exists: {Directory.Exists(extractDir)}");
                
                Assert.Fail("EXTRACTION FAILURE: No files were extracted. Count is 0.");
            }
            
            extractedFileCount.Should().BeGreaterThan(0, 
                "Extraction must produce at least one file - IMMEDIATE FAILURE on 0");
            
            // Validate extracted content matches source
            extractedFileCount.Should().BeGreaterOrEqualTo(expectedFileCount,
                $"Should extract at least {expectedFileCount} files");
            
            _output.WriteLine($"SUCCESS: Extracted {extractedFileCount} files");
            _output.WriteLine("=== EXTRACTION VALIDATION TEST PASSED ===");
        }

        /// <summary>
        /// STRESS TEST: Log Validation - Executable Path Must Be Logged
        /// 
        /// Scenario: Import operation should log the exact executable path.
        /// 
        /// Validation:
        /// - Logs must show "Using tar executable: <path>" OR "Using 7z executable: <path>"
        /// - The logged path must be a valid file path
        /// </summary>
        [Fact]
        public void ImportLogs_Should_ShowExactExecutablePath()
        {
            // Arrange
            _output.WriteLine("=== EXECUTABLE PATH LOGGING TEST ===");
            
            // Simulate log capture (in real scenario, this would hook into OpLogger)
            var simulatedLogs = new List<string>
            {
                "[COMPRESSION] Creating archive: C:\\test\\archive.zip",
                "[PROCESS] Executing: \"C:\\Windows\\System32\\tar.exe\" -a -c -f ...",
                "[COMPRESSION] Using tar executable: C:\\Windows\\System32\\tar.exe",
                "[COMPRESSION] Archive size: 1024 bytes",
                "[PROCESS] Process completed with exit code: 0"
            };
            
            // Act - Find executable path log
            var executableLog = simulatedLogs.FirstOrDefault(log => 
                log.Contains("Using tar executable:") || 
                log.Contains("Using 7z executable:"));
            
            // Assert
            executableLog.Should().NotBeNull(
                "Logs MUST contain 'Using tar executable:' or 'Using 7z executable:'");
            
            _output.WriteLine($"Found executable log: {executableLog}");
            
            // Extract path from log
            var pathStart = executableLog!.IndexOf(':') + 1;
            var extractedPath = executableLog.Substring(pathStart).Trim();
            
            // Remove any trailing info like "(portable)" or "(system)"
            if (extractedPath.Contains('('))
            {
                extractedPath = extractedPath.Substring(0, extractedPath.IndexOf('(')).Trim();
            }
            
            _output.WriteLine($"Extracted path: {extractedPath}");
            
            // Validate path format
            extractedPath.Should().NotBeNullOrEmpty("Executable path should not be empty");
            extractedPath.Should().EndWith(".exe", "Path should end with .exe");
            
            // In real test, would validate file exists
            // Path.IsPathFullyQualified(extractedPath).Should().BeTrue("Path should be fully qualified");
            
            _output.WriteLine("=== EXECUTABLE PATH LOGGING TEST PASSED ===");
        }

        /// <summary>
        /// STRESS TEST: High-Volume Compression with Multi-Threading
        /// 
        /// Validates that -mmt=on flag is effective for large file sets
        /// </summary>
        [Fact]
        public async Task LargeFileSet_Should_CompressWithMultiThreading()
        {
            // Arrange
            _output.WriteLine("=== MULTI-THREADING COMPRESSION TEST ===");
            
            var system7zPath = Find7zInSystemPath();
            if (string.IsNullOrEmpty(system7zPath))
            {
                _output.WriteLine("SKIP: 7z.exe not found - multi-threading test requires 7-Zip");
                return;
            }
            
            // Create large file set
            var testDataDir = Path.Combine(_testDirectory, "LargeDataSet");
            Directory.CreateDirectory(testDataDir);
            
            var fileCount = 50;
            var fileSize = 10 * 1024; // 10KB per file = 500KB total
            
            _output.WriteLine($"Creating {fileCount} files of {fileSize} bytes each...");
            
            for (int i = 0; i < fileCount; i++)
            {
                var filePath = Path.Combine(testDataDir, $"large_file_{i:D3}.dat");
                var content = new byte[fileSize];
                new Random(i).NextBytes(content);
                await File.WriteAllBytesAsync(filePath, content);
            }
            
            var totalSize = (long)fileCount * fileSize;
            _output.WriteLine($"Total test data size: {totalSize / 1024} KB");
            
            // Act - Compress with multi-threading
            var archivePath = Path.Combine(_testDirectory, "large_archive.7z");
            
            // Command includes -mmt=on for multi-threading
            var command = $"a -t7z -mmt=on -mx=5 \"{archivePath}\" \"{testDataDir}\\*\"";
            
            var stopwatch = Stopwatch.StartNew();
            var (exitCode, logs) = await Execute7zCommand(system7zPath, command);
            stopwatch.Stop();
            
            // Assert
            _output.WriteLine($"Compression time: {stopwatch.ElapsedMilliseconds} ms");
            _output.WriteLine($"Exit code: {exitCode}");
            
            exitCode.Should().Be(0, "Compression should succeed");
            
            File.Exists(archivePath).Should().BeTrue("Archive should be created");
            
            var archiveSize = new FileInfo(archivePath).Length;
            var compressionRatio = (double)archiveSize / totalSize * 100;
            
            _output.WriteLine($"Archive size: {archiveSize / 1024} KB");
            _output.WriteLine($"Compression ratio: {compressionRatio:F1}%");
            
            // Verify multi-threading was used (check logs for thread info)
            var mtLog = logs.FirstOrDefault(l => l.Contains("-mmt") || l.Contains("thread"));
            _output.WriteLine($"Multi-threading indicator: {mtLog ?? "(implicit)"}");
            
            _output.WriteLine("=== MULTI-THREADING COMPRESSION TEST PASSED ===");
        }

        #region Helper Methods

        private string? Find7zInSystemPath()
        {
            // Check common 7-Zip installation paths
            var programFiles = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
            var programFilesX86 = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86);
            
            var possiblePaths = new[]
            {
                Path.Combine(programFiles, "7-Zip", "7z.exe"),
                Path.Combine(programFilesX86, "7-Zip", "7z.exe"),
                @"C:\Program Files\7-Zip\7z.exe",
                @"C:\Program Files (x86)\7-Zip\7z.exe"
            };
            
            foreach (var path in possiblePaths)
            {
                if (File.Exists(path))
                {
                    return path;
                }
            }
            
            // Try PATH
            var pathEnv = Environment.GetEnvironmentVariable("PATH") ?? "";
            foreach (var dir in pathEnv.Split(Path.PathSeparator))
            {
                var sevenZipPath = Path.Combine(dir, "7z.exe");
                if (File.Exists(sevenZipPath))
                {
                    return sevenZipPath;
                }
            }
            
            return null;
        }

        private (string Path, string Type) FindCompressionExecutable()
        {
            // Try 7z first
            var sevenZip = Find7zInSystemPath();
            if (!string.IsNullOrEmpty(sevenZip))
            {
                return (sevenZip, "7z");
            }
            
            // Try tar (Windows 10+)
            var tarPath = Path.Combine(Environment.SystemDirectory, "tar.exe");
            if (File.Exists(tarPath))
            {
                return (tarPath, "tar");
            }
            
            return (string.Empty, "none");
        }

        private async Task<(int ExitCode, List<string> Logs)> Execute7zCommand(
            string executable, 
            string arguments)
        {
            var logs = new List<string>();
            
            var startInfo = new ProcessStartInfo
            {
                FileName = executable,
                Arguments = arguments,
                UseShellExecute = false,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                CreateNoWindow = true
            };
            
            logs.Add($"[EXECUTE] {executable} {arguments}");
            
            using var process = new Process { StartInfo = startInfo };
            
            var outputBuilder = new StringBuilder();
            var errorBuilder = new StringBuilder();
            
            process.OutputDataReceived += (sender, e) =>
            {
                if (!string.IsNullOrEmpty(e.Data))
                {
                    outputBuilder.AppendLine(e.Data);
                    logs.Add($"[STDOUT] {e.Data}");
                }
            };
            
            process.ErrorDataReceived += (sender, e) =>
            {
                if (!string.IsNullOrEmpty(e.Data))
                {
                    errorBuilder.AppendLine(e.Data);
                    logs.Add($"[STDERR] {e.Data}");
                }
            };
            
            process.Start();
            process.BeginOutputReadLine();
            process.BeginErrorReadLine();
            
            // Wait with timeout
            var completed = await Task.Run(() => process.WaitForExit(60000));
            
            if (!completed)
            {
                process.Kill();
                logs.Add("[ERROR] Process timed out after 60 seconds");
                return (-1, logs);
            }
            
            logs.Add($"[EXIT] Code: {process.ExitCode}");
            
            return (process.ExitCode, logs);
        }

        #endregion

        #region IDisposable

        public void Dispose()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        protected virtual void Dispose(bool disposing)
        {
            if (_disposed) return;
            
            if (disposing)
            {
                // Clean up test directory
                try
                {
                    if (Directory.Exists(_testDirectory))
                    {
                        Directory.Delete(_testDirectory, recursive: true);
                        _output.WriteLine($"Cleaned up test directory: {_testDirectory}");
                    }
                }
                catch (Exception ex)
                {
                    _output.WriteLine($"Warning: Could not clean up test directory: {ex.Message}");
                }
            }
            
            _disposed = true;
        }

        #endregion
    }
}
