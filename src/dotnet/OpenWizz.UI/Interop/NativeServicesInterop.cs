/*
    Copyright (C) 2026 Sartome

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

using System;
using System.Diagnostics.CodeAnalysis;
using System.Runtime.InteropServices;

namespace OpenWizz.UI.Interop;

// ==========================================================================
// Localization Native Methods
// ==========================================================================

/// <summary>
/// P/Invoke declarations for native localization engine (JSON-based, memory-mapped).
/// Matches LocalizationExports.cpp exports.
/// </summary>
[SuppressMessage("Interoperability", "SYSLIB1054:Use LibraryImportAttribute",
    Justification = "StringBuilder and buffer-based APIs work better with DllImport")]
internal static class LocalizationNative
{
    private const string DllName = "OpenWizz.dll";

    /// <summary>
    /// Initialize the localization engine with a language folder and language code.
    /// </summary>
    /// <returns>Number of keys loaded, or 0 on failure</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Localization_Initialize(
        string languagesFolder,
        string languageCode);

    /// <summary>
    /// Get a localized string by key.
    /// </summary>
    /// <returns>Length of string, or 0 if not found</returns>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Localization_GetString(
        string key,
        [MarshalAs(UnmanagedType.LPWStr)] char[] buffer,
        int bufferSize);

    /// <summary>
    /// Check if a key exists in the current translations.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Localization_HasKey(string key);

    /// <summary>
    /// Get the current language code.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Localization_GetCurrentLanguage(
        [MarshalAs(UnmanagedType.LPWStr)] char[] buffer,
        int bufferSize);

    /// <summary>
    /// Change the current language (reloads from JSON).
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Localization_SetLanguage(
        string languagesFolder,
        string languageCode);

    /// <summary>
    /// Get count of loaded translation keys.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int Localization_GetKeyCount();

    /// <summary>
    /// Clear all loaded translations and reset state.
    /// </summary>
    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void Localization_Clear();
}

// ==========================================================================
// Dependency Manager Native Methods
// ==========================================================================

/// <summary>
/// Dependency status from native DependencyManager.
/// MUST match C++ ExportedDependencyStatus enum.
/// </summary>
public enum NativeDependencyStatus
{
    NotInstalled = 0,
    Installed = 1,
    UpToDate = 2,
    UpdateAvailable = 3,
    CheckFailed = 4
}

/// <summary>
/// Available package manager from native DependencyManager.
/// MUST match C++ ExportedPackageManager enum.
/// </summary>
public enum NativePackageManager
{
    Winget = 0,
    Chocolatey = 1,
    DirectDownload = 2,
    None = 3
}

/// <summary>
/// Dependency info structure. MUST match C++ ExportedDependencyInfo.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeDependencyInfo
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string Name;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
    public string Executable;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)]
    public string Version;

    public NativeDependencyStatus Status;
    public int Required;
    public int InternetRequired;
}

/// <summary>
/// Dependency check result. MUST match C++ ExportedDependencyCheckResult.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeDependencyCheckResult
{
    public int Success;
    public int DependencyCount;
    public NativePackageManager AvailableManager;
    public int InternetAvailable;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string Message;
}

/// <summary>
/// Dependency install result. MUST match C++ ExportedDependencyInstallResult.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeDependencyInstallResult
{
    public int Success;
    public int Installed;
    public int Updated;
    public int Failed;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string Message;

    public int ErrorCount;
}

/// <summary>
/// Progress callback for dependency operations.
/// </summary>
[UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet = CharSet.Unicode)]
public delegate void DependencyProgressCallback(
    [MarshalAs(UnmanagedType.LPWStr)] string operation,
    int current,
    int total,
    int progressPercent);

/// <summary>
/// P/Invoke declarations for native DependencyManager.
/// Matches DependencyManagerExports.cpp exports.
/// </summary>
[SuppressMessage("Interoperability", "SYSLIB1054:Use LibraryImportAttribute",
    Justification = "Complex struct out parameters require DllImport")]
internal static class DependencyManagerNative
{
    private const string DllName = "OpenWizz.dll";

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int DependencyManager_Initialize();

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void DependencyManager_Shutdown();

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void DependencyManager_SetProgressCallback(
        DependencyProgressCallback? callback);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int DependencyManager_CheckDependencies(
        out NativeDependencyCheckResult result,
        [Out] NativeDependencyInfo[] dependencies,
        int maxDependencies);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int DependencyManager_InstallDependencies(
        out NativeDependencyInstallResult result);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int DependencyManager_InstallSingle(
        string dependencyName,
        out NativeDependencyInstallResult result);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int DependencyManager_IsInternetAvailable();

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern NativePackageManager DependencyManager_GetPackageManager();

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int DependencyManager_AreAllSatisfied();

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int DependencyManager_FirstLaunchSetup(
        string appDirectory);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int DependencyManager_GetStatusMessage(
        [MarshalAs(UnmanagedType.LPWStr)] char[] buffer,
        int bufferSize);
}

// ==========================================================================
// Archive Preview Native Methods
// ==========================================================================

/// <summary>
/// Archive preview summary. MUST match C++ ExportedPreviewSummary.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
public struct NativePreviewSummary
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string ArchivePath;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)]
    public string ArchiveType;

    public ulong ArchiveSize;
    public ulong UncompressedSize;
    public double CompressionRatio;
    public int TotalEntries;
    public int FileCount;
    public int DirectoryCount;
    public int IsEncrypted;
    public int IsValid;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string ProfileName;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string ErrorMessage;
}

/// <summary>
/// Archive preview entry. MUST match C++ ExportedPreviewEntry.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
public struct NativePreviewEntry
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string Path;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string Name;

    public int Type;
    public ulong Size;
    public ulong CompressedSize;
    public long ModifiedTime;
    public int IsEncrypted;
}

/// <summary>
/// P/Invoke declarations for archive preview.
/// Matches CoreApiExports_AdvancedFeatures.cpp exports.
/// </summary>
[SuppressMessage("Interoperability", "SYSLIB1054:Use LibraryImportAttribute",
    Justification = "Complex struct out parameters require DllImport")]
internal static class ArchivePreviewNative
{
    private const string DllName = "OpenWizz.dll";

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ArchivePreview_GetQuickSummary(
        string archivePath,
        out NativePreviewSummary summary);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ArchivePreview_GetEntries(
        string archivePath,
        [Out] NativePreviewEntry[] entries,
        int maxEntries,
        out int actualCount);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int ArchivePreview_RequiresPassword(string archivePath);
}

// ==========================================================================
// Forensic Mode Native Methods
// ==========================================================================

/// <summary>
/// P/Invoke declarations for forensic (dead-disk) mode.
/// Matches CoreApiExports_AdvancedFeatures.cpp ForensicMode exports.
/// </summary>
[SuppressMessage("Interoperability", "SYSLIB1054:Use LibraryImportAttribute",
    Justification = "Opaque handle pattern requires DllImport")]
internal static class ForensicModeNative
{
    private const string DllName = "OpenWizz.dll";

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern IntPtr ForensicMode_Create();

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void ForensicMode_Destroy(IntPtr handle);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int ForensicMode_ListDisks(
        IntPtr handle,
        [Out] NativeForensicDisk[] disks,
        int maxDisks,
        out int actualCount);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int ForensicMode_ScanProfiles(
        IntPtr handle,
        int diskIndex,
        [Out] NativeForensicProfile[] profiles,
        int maxProfiles,
        out int actualCount);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int ForensicMode_GetDisk(
        IntPtr handle,
        int diskIndex,
        out NativeForensicDisk disk);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int ForensicMode_GetProfile(
        IntPtr handle,
        int diskIndex,
        int profileIndex,
        out NativeForensicProfile profile);
}

/// <summary>
/// Forensic disk information. MUST match C++ ExportedForensicDisk.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeForensicDisk
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 16)]
    public string DriveLetter;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string Label;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)]
    public string FileSystem;

    public ulong TotalSize;
    public ulong FreeSpace;
    public int IsRemovable;
    public int HasWindowsInstall;
}

/// <summary>
/// Forensic profile information. MUST match C++ ExportedForensicProfile.
/// </summary>
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
public struct NativeForensicProfile
{
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string Username;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string ProfilePath;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string Sid;

    public ulong ProfileSize;
    public int HasNtuserDat;
    public int IsDefaultProfile;
}

// ==========================================================================
// Migration Handle-Based Native Methods
// ==========================================================================

/// <summary>
/// P/Invoke declarations for handle-based migration operations.
/// Matches MigrationExports.cpp exports.
/// </summary>
[SuppressMessage("Interoperability", "SYSLIB1054:Use LibraryImportAttribute",
    Justification = "Complex struct parameters require DllImport")]
internal static class MigrationHandleNative
{
    private const string DllName = "OpenWizz.dll";

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern IntPtr Migration_ExportProfile(
        string sourcePath,
        string destPath,
        string? tempPath,
        string? password,
        int compressionLevel,
        int useVss,
        int includeRegistry,
        int verifyAfterExport);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern IntPtr Migration_ImportProfile(
        string archivePath,
        string destPath,
        string? tempPath,
        string? password,
        int mergeExisting,
        int applyPermissions,
        int includeRegistry,
        int verifyAfterImport);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern int Migration_WaitForCompletion(
        IntPtr handle,
        int timeoutMs);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void Migration_RequestCancel(IntPtr handle);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
    public static extern void Migration_ReleaseHandle(IntPtr handle);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Migration_ValidateExportConfig(
        string sourcePath,
        string destPath);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Migration_ValidateImportConfig(
        string archivePath,
        string destPath);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern long Migration_CalculateProfileSize(string profilePath);

    [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
    public static extern int Migration_HasLockedFiles(string profilePath);
}
