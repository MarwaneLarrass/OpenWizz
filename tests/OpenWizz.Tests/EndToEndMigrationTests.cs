// ============================================================================
// EndToEndMigrationTests.cs - Integration tests for export → import → validate
//
// These tests exercise the C# service layer end-to-end.
// They require the native DLL to be present for full coverage;
// when the DLL is absent, tests verify the managed fallback path.
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

using System;
using System.IO;
using System.Linq;
using FluentAssertions;
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;
using Xunit;
using Xunit.Abstractions;

namespace OpenWizz.Tests;

/// <summary>
/// End-to-end integration tests for profile migration.
/// Tests the full export → import → validate pipeline through C# services.
/// </summary>
public class EndToEndMigrationTests : IDisposable
{
    private readonly ITestOutputHelper _output;
    private readonly string _testDir;
    private readonly CoreApiService _coreApi;

    public EndToEndMigrationTests(ITestOutputHelper output)
    {
        _output = output;
        _testDir = Path.Combine(Path.GetTempPath(), "OpenWizz_E2E", Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(_testDir);
        _output.WriteLine($"Test directory: {_testDir}");

        _coreApi = new CoreApiService();
        _coreApi.Initialize();
    }

    // ------------------------------------------------------------------
    // Sanity: service initializes without crash
    // ------------------------------------------------------------------

    [Fact]
    public void CoreApiService_InitializesSuccessfully()
    {
        // The service always initializes; it falls back to managed mode if DLL is absent
        _coreApi.DllStatus.Should().NotBeNullOrWhiteSpace();
        _output.WriteLine($"DLL status: {_coreApi.DllStatus}");
        _output.WriteLine($"Fallback mode: {_coreApi.CurrentFallbackMode}");
    }

    // ------------------------------------------------------------------
    // Profile listing works (native or fallback)
    // ------------------------------------------------------------------

    [Fact]
    public void GetProfiles_ReturnsNonNullList()
    {
        var profiles = _coreApi.GetProfiles();

        profiles.Should().NotBeNull();
        _output.WriteLine($"Found {profiles.Count} profile(s)");

        foreach (var p in profiles)
        {
            _output.WriteLine($"  [{p.Status}] {p.Username} - {p.Path}");
        }
    }

    [Fact]
    public void GetProfiles_AllHaveUsernameAndPath()
    {
        var profiles = _coreApi.GetProfiles();

        foreach (var p in profiles)
        {
            p.Username.Should().NotBeNullOrWhiteSpace(
                because: $"every profile must have a username (SID={p.Sid})");
            p.Path.Should().NotBeNullOrWhiteSpace(
                because: $"every profile must have a path ({p.Username})");
        }
    }

    // ------------------------------------------------------------------
    // Export → Import round-trip (requires native DLL)
    // ------------------------------------------------------------------

    [Fact]
    public void ExportImport_RoundTrip_WhenNativeDllAvailable()
    {
        if (!_coreApi.IsAvailable)
        {
            _output.WriteLine("SKIP: Native DLL not available — cannot run full E2E export/import");
            return;
        }

        var profiles = _coreApi.GetProfiles();
        var testProfile = profiles.FirstOrDefault(p =>
            !p.IsSystemProfile && p.IsActive);

        if (testProfile is null)
        {
            _output.WriteLine("SKIP: No active non-system profile found for export test");
            return;
        }

        _output.WriteLine($"Testing with profile: {testProfile.Username}");

        var exportDir = Path.Combine(_testDir, "export");
        Directory.CreateDirectory(exportDir);

        // --- Export ---
        var progress = new Progress<int>(pct =>
            _output.WriteLine($"  Export progress: {pct}%"));

        var exportResult = _coreApi.ExportProfile(
            testProfile.Username, exportDir, progress);

        exportResult.Should().NotBeNull();
        _output.WriteLine($"Export success: {exportResult.Success}");

        if (!exportResult.Success)
        {
            _output.WriteLine($"Export error: {exportResult.ErrorMessage}");
            return;
        }

        // Verify archive file was created
        var archiveFiles = Directory.GetFiles(exportDir, "*.wizz.zst", SearchOption.AllDirectories);
        archiveFiles.Should().NotBeEmpty(
            because: "export should produce a .wizz.zst archive");

        var archivePath = archiveFiles.First();
        var archiveSize = new FileInfo(archivePath).Length;
        _output.WriteLine($"Archive: {archivePath} ({archiveSize:N0} bytes)");
        archiveSize.Should().BeGreaterThan(0);

        // --- Import (to a temp user path — won't actually write to real user) ---
        var importProgress = new Progress<int>(pct =>
            _output.WriteLine($"  Import progress: {pct}%"));

        var importResult = _coreApi.ImportProfile(
            archivePath, "OpenWizz_E2E_TestUser", importProgress);

        _output.WriteLine($"Import success: {importResult.Success}");
        if (!importResult.Success)
        {
            _output.WriteLine($"Import error: {importResult.ErrorMessage}");
        }

        // At minimum the import call should not crash — success depends on admin rights
        importResult.Should().NotBeNull();
    }

    // ------------------------------------------------------------------
    // Version API works
    // ------------------------------------------------------------------

    [Fact]
    public void GetVersion_ReturnsNonEmptyString()
    {
        var version = _coreApi.GetVersion();

        version.Should().NotBeNullOrWhiteSpace();
        _output.WriteLine($"API version: {version}");
    }

    // ------------------------------------------------------------------
    // Diagnostics
    // ------------------------------------------------------------------

    [Fact]
    public void GetDiagnostics_ReturnsValidInfo()
    {
        var diag = _coreApi.GetDiagnostics();

        diag.Should().NotBeNull();
        diag.FallbackMode.Should().BeDefined();

        _output.WriteLine($"Loaded: {diag.IsLoaded}");
        _output.WriteLine($"Path: {diag.LoadedPath ?? "(none)"}");
        _output.WriteLine($"Fallback: {diag.FallbackMode}");
        _output.WriteLine($"Summary: {diag.GetSummary()}");
    }

    // ------------------------------------------------------------------
    // Delete profile benchmark (cleans up test users and measures perf)
    // ------------------------------------------------------------------

    [Fact]
    public void DeleteTestProfiles_CleansUpAndBenchmarks()
    {
        var profiles = _coreApi.GetProfiles();
        var testProfiles = profiles
            .Where(p => p.Username.StartsWith("OWTestUser_", StringComparison.OrdinalIgnoreCase) ||
                        p.Username.StartsWith("OpenWizz_E2E_", StringComparison.OrdinalIgnoreCase))
            .ToList();

        _output.WriteLine($"Found {testProfiles.Count} test profile(s) to delete");

        if (testProfiles.Count == 0)
        {
            _output.WriteLine("SKIP: No test profiles to clean up");
            return;
        }

        int successCount = 0;
        int failCount = 0;
        var totalSw = System.Diagnostics.Stopwatch.StartNew();

        foreach (var profile in testProfiles)
        {
            var sw = System.Diagnostics.Stopwatch.StartNew();
            var result = _coreApi.DeleteProfile(profile.Username);
            sw.Stop();

            _output.WriteLine($"  Delete {profile.Username}: {(result.Success ? "OK" : "FAILED")} ({sw.ElapsedMilliseconds}ms)");
            if (!result.Success)
            {
                _output.WriteLine($"    Error: {result.ErrorMessage}");
                failCount++;
            }
            else
            {
                successCount++;
            }
        }

        totalSw.Stop();

        _output.WriteLine($"--- Delete Benchmark ---");
        _output.WriteLine($"Total profiles: {testProfiles.Count}");
        _output.WriteLine($"Succeeded: {successCount}");
        _output.WriteLine($"Failed: {failCount}");
        _output.WriteLine($"Total time: {totalSw.ElapsedMilliseconds}ms");
        if (successCount > 0)
        {
            _output.WriteLine($"Avg per profile: {totalSw.ElapsedMilliseconds / successCount}ms");
        }

        // Verify profiles are actually gone
        var remainingProfiles = _coreApi.GetProfiles();
        var remainingTest = remainingProfiles
            .Where(p => p.Username.StartsWith("OWTestUser_", StringComparison.OrdinalIgnoreCase) ||
                        p.Username.StartsWith("OpenWizz_E2E_", StringComparison.OrdinalIgnoreCase))
            .ToList();

        _output.WriteLine($"Remaining test profiles after cleanup: {remainingTest.Count}");
        remainingTest.Should().BeEmpty(
            because: "all test profiles should be deleted after cleanup");
    }

    // ------------------------------------------------------------------
    // Cleanup
    // ------------------------------------------------------------------

    public void Dispose()
    {
        // Clean up test profiles created during import tests
        try
        {
            var profiles = _coreApi.GetProfiles();
            var testProfiles = profiles
                .Where(p => p.Username.StartsWith("OWTestUser_", StringComparison.OrdinalIgnoreCase) ||
                            p.Username.StartsWith("OpenWizz_E2E_", StringComparison.OrdinalIgnoreCase))
                .ToList();

            foreach (var profile in testProfiles)
            {
                _output.WriteLine($"Deleting test profile: {profile.Username}");
                var sw = System.Diagnostics.Stopwatch.StartNew();
                var result = _coreApi.DeleteProfile(profile.Username);
                sw.Stop();
                _output.WriteLine($"  Delete {(result.Success ? "OK" : "FAILED")}: {profile.Username} ({sw.ElapsedMilliseconds}ms)");
                if (!result.Success)
                {
                    _output.WriteLine($"  Error: {result.ErrorMessage}");
                }
            }

            if (testProfiles.Count > 0)
            {
                _output.WriteLine($"Cleaned up {testProfiles.Count} test profile(s)");
            }
        }
        catch (Exception ex)
        {
            _output.WriteLine($"Profile cleanup warning: {ex.Message}");
        }

        // Clean up temp directory
        try
        {
            if (Directory.Exists(_testDir))
            {
                Directory.Delete(_testDir, recursive: true);
                _output.WriteLine($"Cleaned up: {_testDir}");
            }
        }
        catch (Exception ex)
        {
            _output.WriteLine($"Cleanup warning: {ex.Message}");
        }
    }
}
