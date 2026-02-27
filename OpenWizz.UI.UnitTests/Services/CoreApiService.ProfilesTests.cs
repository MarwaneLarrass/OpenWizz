// ============================================================================
// CoreApiService.Profiles.Tests.cs
// Unit tests for CoreApiService.RefreshProfiles method
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Security.Principal;
using System.Text;

using Microsoft.VisualStudio.TestTools.UnitTesting;
using Microsoft.Win32;
using Moq;
using OpenWizz.UI.Interop;
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Services.UnitTests;


/// <summary>
/// Tests for CoreApiService.RefreshProfiles method
/// </summary>
[TestClass]
[SupportedOSPlatform("windows")]
public partial class CoreApiServiceTests
{
    /// <summary>
    /// Tests that RefreshProfiles invalidates cache and calls native API when in normal mode
    /// </summary>
    [TestMethod]
    public void RefreshProfiles_WhenInNormalModeWithValidCoreApi_CallsNativeRefreshProfiles()
    {
        // Arrange
        var mockCoreApi = new Mock<ManagedCoreApi>();
        mockCoreApi.Setup(x => x.RefreshProfiles()).Verifiable();

        var service = new TestableCoreApiService(mockCoreApi.Object, FallbackMode.None);

        // Act
        service.RefreshProfiles();

        // Assert
        mockCoreApi.Verify(x => x.RefreshProfiles(), Times.Once());
        Assert.IsNull(service.CachedProfiles);
        Assert.AreEqual(DateTime.MinValue, service.CacheTimestamp);
    }

    /// <summary>
    /// Tests that RefreshProfiles invalidates cache but doesn't call native API in fallback mode
    /// </summary>
    [TestMethod]
    [DataRow(FallbackMode.ManagedBasic)]
    [DataRow(FallbackMode.Unavailable)]
    public void RefreshProfiles_WhenInFallbackMode_DoesNotCallNativeApi(FallbackMode fallbackMode)
    {
        // Arrange
        var mockCoreApi = new Mock<ManagedCoreApi>();
        var service = new TestableCoreApiService(mockCoreApi.Object, fallbackMode);

        // Act
        service.RefreshProfiles();

        // Assert
        mockCoreApi.Verify(x => x.RefreshProfiles(), Times.Never());
        Assert.IsNull(service.CachedProfiles);
        Assert.AreEqual(DateTime.MinValue, service.CacheTimestamp);
    }

    /// <summary>
    /// Tests that RefreshProfiles completes without error when coreApi is null
    /// </summary>
    [TestMethod]
    public void RefreshProfiles_WhenCoreApiIsNull_CompletesWithoutError()
    {
        // Arrange
        var service = new TestableCoreApiService(null, FallbackMode.None);

        // Act & Assert - should not throw
        service.RefreshProfiles();

        Assert.IsNull(service.CachedProfiles);
        Assert.AreEqual(DateTime.MinValue, service.CacheTimestamp);
    }

    /// <summary>
    /// Tests that RefreshProfiles catches and swallows EntryPointNotFoundException
    /// for backward compatibility with older DLL versions
    /// </summary>
    [TestMethod]
    public void RefreshProfiles_WhenEntryPointNotFoundExceptionThrown_SwallowsException()
    {
        // Arrange
        var mockCoreApi = new Mock<ManagedCoreApi>();
        mockCoreApi.Setup(x => x.RefreshProfiles())
            .Throws(new EntryPointNotFoundException("RefreshProfiles not found"));

        var service = new TestableCoreApiService(mockCoreApi.Object, FallbackMode.None);

        // Act & Assert - should not throw
        service.RefreshProfiles();

        Assert.IsNull(service.CachedProfiles);
        Assert.AreEqual(DateTime.MinValue, service.CacheTimestamp);
    }

    /// <summary>
    /// Tests that RefreshProfiles invalidates cache regardless of fallback mode
    /// when existing cache is present
    /// </summary>
    [TestMethod]
    public void RefreshProfiles_WhenCachedProfilesExist_InvalidatesCache()
    {
        // Arrange
        var service = new TestableCoreApiService(null, FallbackMode.ManagedBasic);

        // Set up initial cache state using reflection since fields are private
        var cachedProfiles = new List<UserProfile>
        {
            new UserProfile { Username = "TestUser", Sid = "S-1-5-21-123" }
        };
        service.SetCachedProfiles(cachedProfiles);
        service.SetCacheTimestamp(DateTime.UtcNow);

        // Verify initial state
        Assert.IsNotNull(service.CachedProfiles);
        Assert.AreNotEqual(DateTime.MinValue, service.CacheTimestamp);

        // Act
        service.RefreshProfiles();

        // Assert
        Assert.IsNull(service.CachedProfiles);
        Assert.AreEqual(DateTime.MinValue, service.CacheTimestamp);
    }

    /// <summary>
    /// Tests that RefreshProfiles works correctly with all FallbackMode enum values
    /// including edge case of explicit zero cast
    /// </summary>
    [TestMethod]
    [DataRow(FallbackMode.None)]
    [DataRow(FallbackMode.ManagedBasic)]
    [DataRow(FallbackMode.Unavailable)]
    public void RefreshProfiles_WithAllFallbackModes_CompletesSuccessfully(FallbackMode mode)
    {
        // Arrange
        var mockCoreApi = new Mock<ManagedCoreApi>();
        mockCoreApi.Setup(x => x.RefreshProfiles()).Verifiable();

        var service = new TestableCoreApiService(mockCoreApi.Object, mode);

        // Act
        service.RefreshProfiles();

        // Assert
        if (mode == FallbackMode.None)
        {
            mockCoreApi.Verify(x => x.RefreshProfiles(), Times.Once());
        }
        else
        {
            mockCoreApi.Verify(x => x.RefreshProfiles(), Times.Never());
        }

        Assert.IsNull(service.CachedProfiles);
        Assert.AreEqual(DateTime.MinValue, service.CacheTimestamp);
    }

    /// <summary>
    /// Testable wrapper for CoreApiService that allows injecting dependencies
    /// and accessing internal state for verification
    /// </summary>
    private class TestableCoreApiService : CoreApiService
    {
        private static readonly FieldInfo _coreApiField = typeof(CoreApiService)
            .GetField("_coreApi", BindingFlags.NonPublic | BindingFlags.Instance)!;

        private static readonly FieldInfo _fallbackModeField = typeof(CoreApiService)
            .GetField("_fallbackMode", BindingFlags.NonPublic | BindingFlags.Instance)!;

        private static readonly FieldInfo _cachedProfilesField = typeof(CoreApiService)
            .GetField("_cachedProfiles", BindingFlags.NonPublic | BindingFlags.Instance)!;

        private static readonly FieldInfo _cacheTimestampField = typeof(CoreApiService)
            .GetField("_cacheTimestamp", BindingFlags.NonPublic | BindingFlags.Instance)!;

        public TestableCoreApiService(ManagedCoreApi? coreApi, FallbackMode fallbackMode)
        {
            _coreApiField.SetValue(this, coreApi);
            _fallbackModeField.SetValue(this, fallbackMode);
        }

        public List<UserProfile>? CachedProfiles =>
            (List<UserProfile>?)_cachedProfilesField.GetValue(this);

        public DateTime CacheTimestamp =>
            (DateTime)_cacheTimestampField.GetValue(this)!;

        public void SetCachedProfiles(List<UserProfile>? profiles)
        {
            _cachedProfilesField.SetValue(this, profiles);
        }

        public void SetCacheTimestamp(DateTime timestamp)
        {
            _cacheTimestampField.SetValue(this, timestamp);
        }
    }

}