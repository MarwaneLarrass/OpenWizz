// ============================================================================
// CpuFeaturesInterop.cs
// CPU Feature Detection Interop for OpenWizz UI
//
// Provides managed access to CPU feature detection from the native core.
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

using System;
using System.Runtime.InteropServices;
using System.Text;

namespace OpenWizz.Interop;

/// <summary>
/// CPU feature flags matching the native enum.
/// </summary>
[Flags]
public enum CpuFeature : uint
{
    None = 0,

    // x86/x64 SIMD Features
    SSE2 = 1 << 0,
    SSE3 = 1 << 1,
    SSSE3 = 1 << 2,
    SSE41 = 1 << 3,
    SSE42 = 1 << 4,
    AVX = 1 << 5,
    AVX2 = 1 << 6,
    FMA = 1 << 7,
    AVX512F = 1 << 8,
    AVX512BW = 1 << 9,
    AVX512VL = 1 << 10,

    // Crypto Acceleration
    AESNI = 1 << 16,
    SHA = 1 << 17,
    PCLMULQDQ = 1 << 18,

    // Other Features
    POPCNT = 1 << 20,
    LZCNT = 1 << 21,
    BMI1 = 1 << 22,
    BMI2 = 1 << 23,

    // OS Support
    OsAVX = 1 << 28,
    OsAVX512 = 1 << 29,
}

/// <summary>
/// CPU capability level for dispatch decisions.
/// </summary>
public enum CpuCapabilityLevel : byte
{
    /// <summary>SSE2 only (oldest x64 CPUs)</summary>
    Baseline = 0,

    /// <summary>SSE4.2 + POPCNT (Core 2 era)</summary>
    SSE4 = 1,

    /// <summary>AVX + AES-NI (Sandy Bridge 2011)</summary>
    AVX = 2,

    /// <summary>AVX2 + FMA + BMI (Haswell 2013)</summary>
    AVX2 = 3,

    /// <summary>AVX-512 (Skylake-X, Ice Lake)</summary>
    AVX512 = 4,
}

/// <summary>
/// CPU information structure matching the native layout.
/// </summary>
[StructLayout(LayoutKind.Sequential, Pack = 8, CharSet = CharSet.Unicode)]
public struct NativeCpuInfo
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 16)]
    public string Vendor;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
    public string Brand;

    public uint Features;
    public byte CapabilityLevel;

    [MarshalAs(UnmanagedType.ByValArray, SizeConst = 3)]
    public byte[] Reserved1;

    public uint CacheL1D;
    public uint CacheL2;
    public uint CacheL3;
    public uint PhysicalCores;
    public uint LogicalCores;
    public uint RecommendedThreads;
}

/// <summary>
/// Managed wrapper for CPU feature detection.
/// </summary>
public static class CpuFeatures
{
    private const string DllName = "OpenWizz.dll";

    #region Native Imports

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    private static extern int GetCpuInfo(out NativeCpuInfo info);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    private static extern int GetCpuCapabilityLevel();

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    private static extern int HasCpuFeature(uint featureFlag);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    private static extern int GetCpuFeatureString(
        [Out] StringBuilder buffer,
        int bufferSize);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    private static extern uint GetRecommendedThreadCount();

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    private static extern int GetSimdImplementationName(
        [Out] StringBuilder buffer,
        int bufferSize);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    private static extern void LogCpuDetectionResults();

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    private static extern uint CalculateCrc32c(
        uint initialCrc,
        IntPtr data,
        nuint length);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    private static extern int FastBufferCompare(
        IntPtr buffer1,
        IntPtr buffer2,
        nuint length);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    private static extern int IsBufferAllZeros(
        IntPtr buffer,
        nuint length);

    #endregion

    #region Cached State

    private static NativeCpuInfo? _cachedInfo;
    private static readonly object _lock = new();

    #endregion

    #region Public API

    /// <summary>
    /// Gets detected CPU information.
    /// </summary>
    public static NativeCpuInfo GetInfo()
    {
        if (_cachedInfo.HasValue)
            return _cachedInfo.Value;

        lock (_lock)
        {
            if (_cachedInfo.HasValue)
                return _cachedInfo.Value;

            var result = GetCpuInfo(out var info);
            if (result == 0)
            {
                _cachedInfo = info;
                return info;
            }

            // Return empty info on error
            return new NativeCpuInfo();
        }
    }

    /// <summary>
    /// Gets the CPU capability level.
    /// </summary>
    public static CpuCapabilityLevel CapabilityLevel
    {
        get
        {
            var info = GetInfo();
            return (CpuCapabilityLevel)info.CapabilityLevel;
        }
    }

    /// <summary>
    /// Gets the detected CPU features.
    /// </summary>
    public static CpuFeature DetectedFeatures
    {
        get
        {
            var info = GetInfo();
            return (CpuFeature)info.Features;
        }
    }

    /// <summary>
    /// Checks if a specific feature is supported.
    /// </summary>
    public static bool HasFeature(CpuFeature feature)
    {
        return (DetectedFeatures & feature) == feature;
    }

    /// <summary>
    /// Gets the CPU vendor string (e.g., "GenuineIntel", "AuthenticAMD").
    /// </summary>
    public static string Vendor => GetInfo().Vendor ?? "Unknown";

    /// <summary>
    /// Gets the CPU brand string (e.g., "Intel(R) Core(TM) i7-10700K").
    /// </summary>
    public static string Brand => GetInfo().Brand?.Trim() ?? "Unknown";

    /// <summary>
    /// Gets the number of physical CPU cores.
    /// </summary>
    public static uint PhysicalCores => GetInfo().PhysicalCores;

    /// <summary>
    /// Gets the number of logical CPU cores (including SMT/Hyperthreading).
    /// </summary>
    public static uint LogicalCores => GetInfo().LogicalCores;

    /// <summary>
    /// Gets the recommended thread count for parallel operations.
    /// </summary>
    public static uint RecommendedThreads => GetInfo().RecommendedThreads;

    /// <summary>
    /// Gets L1 data cache size in KB.
    /// </summary>
    public static uint CacheL1D => GetInfo().CacheL1D;

    /// <summary>
    /// Gets L2 cache size in KB.
    /// </summary>
    public static uint CacheL2 => GetInfo().CacheL2;

    /// <summary>
    /// Gets L3 cache size in KB.
    /// </summary>
    public static uint CacheL3 => GetInfo().CacheL3;

    /// <summary>
    /// Gets a comma-separated string of detected features.
    /// </summary>
    public static string FeatureString
    {
        get
        {
            var buffer = new StringBuilder(512);
            var len = GetCpuFeatureString(buffer, buffer.Capacity);
            return len > 0 ? buffer.ToString() : string.Empty;
        }
    }

    /// <summary>
    /// Gets the name of the SIMD implementation being used.
    /// </summary>
    public static string SimdImplementation
    {
        get
        {
            var buffer = new StringBuilder(64);
            var len = GetSimdImplementationName(buffer, buffer.Capacity);
            return len > 0 ? buffer.ToString() : "Unknown";
        }
    }

    /// <summary>
    /// Logs CPU detection results to the native logging system.
    /// </summary>
    public static void LogDetectionResults()
    {
        LogCpuDetectionResults();
    }

    /// <summary>
    /// Gets a human-readable summary of CPU capabilities.
    /// </summary>
    public static string GetSummary()
    {
        var info = GetInfo();
        var levelName = CapabilityLevel switch
        {
            CpuCapabilityLevel.Baseline => "Baseline (SSE2)",
            CpuCapabilityLevel.SSE4 => "SSE4.2",
            CpuCapabilityLevel.AVX => "AVX",
            CpuCapabilityLevel.AVX2 => "AVX2",
            CpuCapabilityLevel.AVX512 => "AVX-512",
            _ => "Unknown"
        };

        return $"""
            CPU: {Brand}
            Vendor: {Vendor}
            Cores: {PhysicalCores} physical, {LogicalCores} logical
            Cache: L1D={CacheL1D}KB, L2={CacheL2}KB, L3={CacheL3}KB
            Capability Level: {levelName}
            SIMD Implementation: {SimdImplementation}
            Features: {FeatureString}
            Recommended Threads: {RecommendedThreads}
            """;
    }

    #endregion

    #region Performance Helpers

    /// <summary>
    /// Gets the optimal buffer size based on cache sizes.
    /// </summary>
    public static int GetOptimalBufferSize()
    {
        var info = GetInfo();

        // Use L2 cache size as a guide, capped at reasonable limits
        if (info.CacheL2 > 0)
        {
            // Use 1/4 of L2 cache, between 64KB and 4MB
            int optimalKb = (int)(info.CacheL2 / 4);
            optimalKb = Math.Max(64, Math.Min(4096, optimalKb));
            return optimalKb * 1024;
        }

        // Default to 256KB if cache info unavailable
        return 256 * 1024;
    }

    /// <summary>
    /// Checks if hardware AES acceleration is available.
    /// </summary>
    public static bool HasHardwareAes => HasFeature(CpuFeature.AESNI);

    /// <summary>
    /// Checks if hardware SHA acceleration is available.
    /// </summary>
    public static bool HasHardwareSha => HasFeature(CpuFeature.SHA);

    /// <summary>
    /// Checks if AVX2 is available (recommended for optimal performance).
    /// </summary>
    public static bool HasAvx2 => HasFeature(CpuFeature.AVX2);

    #endregion
}
