// ============================================================================
// Wow64Helper.cs
// WOW64 Registry and File System Redirection Utilities
//
// Purpose:
// - Handle registry key redirection for 32-bit apps on 64-bit Windows
// - Handle System32/SysWOW64 path redirection
// - Provide consistent behavior across architectures
//
// WOW64 Behavior:
// - 32-bit apps accessing HKLM\Software are redirected to HKLM\Software\WOW6432Node
// - 32-bit apps accessing %SystemRoot%\System32 are redirected to SysWOW64
// - These helpers allow explicit access to either location
//
// Copyright (c) 2025-2026 OpenWizz
// ============================================================================

using System;
using System.Runtime.InteropServices;
using Microsoft.Win32;

namespace OpenWizz.UI.Helpers
{
    /// <summary>
    /// Registry view for WOW64 operations
    /// </summary>
    public enum RegistryViewType
    {
        /// <summary>Use default view based on process architecture</summary>
        Default = 0,
        /// <summary>Force 32-bit registry view (WOW6432Node on 64-bit OS)</summary>
        Registry32 = 1,
        /// <summary>Force 64-bit registry view (native on 64-bit OS)</summary>
        Registry64 = 2
    }

    /// <summary>
    /// Helper class for WOW64 registry and file system operations
    /// </summary>
    public static class Wow64Helper
    {
        #region P/Invoke Declarations

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern IntPtr GetCurrentProcess();

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool IsWow64Process(IntPtr hProcess, out bool isWow64);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool Wow64DisableWow64FsRedirection(out IntPtr oldValue);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool Wow64RevertWow64FsRedirection(IntPtr oldValue);

        [DllImport("advapi32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        private static extern int RegOpenKeyExW(
            IntPtr hKey,
            string lpSubKey,
            uint ulOptions,
            uint samDesired,
            out IntPtr phkResult);

        [DllImport("advapi32.dll", SetLastError = true)]
        private static extern int RegCloseKey(IntPtr hKey);

        // Registry access rights
        private const uint KEY_READ = 0x20019;
        private const uint KEY_WRITE = 0x20006;
        private const uint KEY_ALL_ACCESS = 0xF003F;
        private const uint KEY_WOW64_32KEY = 0x0200;
        private const uint KEY_WOW64_64KEY = 0x0100;

        // Registry predefined keys
        private static readonly IntPtr HKEY_LOCAL_MACHINE = new IntPtr(unchecked((int)0x80000002));
        private static readonly IntPtr HKEY_CURRENT_USER = new IntPtr(unchecked((int)0x80000001));
        private static readonly IntPtr HKEY_CLASSES_ROOT = new IntPtr(unchecked((int)0x80000000));
        private static readonly IntPtr HKEY_USERS = new IntPtr(unchecked((int)0x80000003));

        #endregion

        #region Properties

        /// <summary>
        /// True if current process is 32-bit
        /// </summary>
        public static bool Is32BitProcess => IntPtr.Size == 4;

        /// <summary>
        /// True if current process is 64-bit
        /// </summary>
        public static bool Is64BitProcess => IntPtr.Size == 8;

        /// <summary>
        /// True if running as 32-bit process on 64-bit Windows (WOW64)
        /// </summary>
        public static bool IsWow64
        {
            get
            {
                if (Is64BitProcess)
                    return false;

                try
                {
                    bool isWow64;
                    if (IsWow64Process(GetCurrentProcess(), out isWow64))
                        return isWow64;
                }
                catch
                {
                    // On very old systems without IsWow64Process
                }

                return false;
            }
        }

        /// <summary>
        /// True if operating system is 64-bit
        /// </summary>
        public static bool Is64BitOperatingSystem => Environment.Is64BitOperatingSystem;

        /// <summary>
        /// Current process architecture string
        /// </summary>
        public static string ProcessArchitecture => Is64BitProcess ? "x64" : "x86";

        #endregion

        #region File System Redirection

        /// <summary>
        /// Temporarily disable WOW64 file system redirection.
        /// MUST be paired with RestoreFileSystemRedirection.
        /// Only needed when a 32-bit app needs to access the real System32 folder.
        /// </summary>
        /// <returns>Redirection state to pass to RestoreFileSystemRedirection</returns>
        public static IntPtr DisableFileSystemRedirection()
        {
            if (!IsWow64)
                return IntPtr.Zero;

            IntPtr oldValue;
            if (Wow64DisableWow64FsRedirection(out oldValue))
                return oldValue;

            return IntPtr.Zero;
        }

        /// <summary>
        /// Restore WOW64 file system redirection after DisableFileSystemRedirection
        /// </summary>
        /// <param name="oldValue">Value returned by DisableFileSystemRedirection</param>
        public static void RestoreFileSystemRedirection(IntPtr oldValue)
        {
            if (!IsWow64)
                return;

            Wow64RevertWow64FsRedirection(oldValue);
        }

        /// <summary>
        /// Execute an action with file system redirection disabled
        /// </summary>
        /// <param name="action">Action to execute</param>
        public static void WithoutFileSystemRedirection(Action action)
        {
            if (!IsWow64)
            {
                action();
                return;
            }

            IntPtr oldValue = DisableFileSystemRedirection();
            try
            {
                action();
            }
            finally
            {
                RestoreFileSystemRedirection(oldValue);
            }
        }

        /// <summary>
        /// Execute a function with file system redirection disabled
        /// </summary>
        /// <typeparam name="T">Return type</typeparam>
        /// <param name="func">Function to execute</param>
        /// <returns>Function result</returns>
        public static T WithoutFileSystemRedirection<T>(Func<T> func)
        {
            if (!IsWow64)
            {
                return func();
            }

            IntPtr oldValue = DisableFileSystemRedirection();
            try
            {
                return func();
            }
            finally
            {
                RestoreFileSystemRedirection(oldValue);
            }
        }

        #endregion

        #region Registry Redirection

        /// <summary>
        /// Get the RegistryView to use for a given view type
        /// </summary>
        /// <param name="viewType">Desired view type</param>
        /// <returns>.NET RegistryView enum value</returns>
        public static RegistryView GetRegistryView(RegistryViewType viewType)
        {
            return viewType switch
            {
                RegistryViewType.Registry32 => RegistryView.Registry32,
                RegistryViewType.Registry64 => RegistryView.Registry64,
                _ => RegistryView.Default
            };
        }

        /// <summary>
        /// Open a registry key with explicit architecture
        /// </summary>
        /// <param name="hive">Registry hive (LocalMachine, CurrentUser, etc.)</param>
        /// <param name="subKey">Subkey path</param>
        /// <param name="viewType">32-bit or 64-bit view</param>
        /// <param name="writable">Open for writing</param>
        /// <returns>RegistryKey or null if not found</returns>
        public static RegistryKey? OpenKey(
            RegistryHive hive, 
            string subKey, 
            RegistryViewType viewType = RegistryViewType.Default,
            bool writable = false)
        {
            var view = GetRegistryView(viewType);
            
            try
            {
                var baseKey = RegistryKey.OpenBaseKey(hive, view);
                return baseKey.OpenSubKey(subKey, writable);
            }
            catch
            {
                return null;
            }
        }

        /// <summary>
        /// Check if a registry key exists in specific view
        /// </summary>
        /// <param name="hive">Registry hive</param>
        /// <param name="subKey">Subkey path</param>
        /// <param name="viewType">32-bit or 64-bit view</param>
        /// <returns>True if key exists</returns>
        public static bool KeyExists(
            RegistryHive hive, 
            string subKey, 
            RegistryViewType viewType = RegistryViewType.Default)
        {
            using var key = OpenKey(hive, subKey, viewType);
            return key != null;
        }

        /// <summary>
        /// Get registry value with explicit architecture
        /// </summary>
        /// <param name="hive">Registry hive</param>
        /// <param name="subKey">Subkey path</param>
        /// <param name="valueName">Value name</param>
        /// <param name="viewType">32-bit or 64-bit view</param>
        /// <returns>Value or null if not found</returns>
        public static object? GetValue(
            RegistryHive hive, 
            string subKey, 
            string valueName,
            RegistryViewType viewType = RegistryViewType.Default)
        {
            using var key = OpenKey(hive, subKey, viewType);
            return key?.GetValue(valueName);
        }

        /// <summary>
        /// Set registry value with explicit architecture
        /// </summary>
        /// <param name="hive">Registry hive</param>
        /// <param name="subKey">Subkey path</param>
        /// <param name="valueName">Value name</param>
        /// <param name="value">Value to set</param>
        /// <param name="viewType">32-bit or 64-bit view</param>
        /// <returns>True on success</returns>
        public static bool SetValue(
            RegistryHive hive,
            string subKey,
            string valueName,
            object value,
            RegistryViewType viewType = RegistryViewType.Default)
        {
            try
            {
                using var key = OpenKey(hive, subKey, viewType, writable: true);
                if (key != null)
                {
                    key.SetValue(valueName, value);
                    return true;
                }
            }
            catch
            {
            }
            return false;
        }

        #endregion

        #region Path Helpers

        /// <summary>
        /// Get the real System32 folder path (even from 32-bit process)
        /// </summary>
        public static string GetSystem32Path()
        {
            string windowsPath = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            
            if (IsWow64)
            {
                // Running as 32-bit on 64-bit Windows
                // System32 would normally redirect to SysWOW64
                // Return the real path using Sysnative
                return System.IO.Path.Combine(windowsPath, "Sysnative");
            }
            
            return System.IO.Path.Combine(windowsPath, "System32");
        }

        /// <summary>
        /// Get the SysWOW64 folder path (32-bit system files on 64-bit Windows)
        /// Returns empty string on 32-bit Windows
        /// </summary>
        public static string GetSysWOW64Path()
        {
            if (!Is64BitOperatingSystem)
                return string.Empty;

            string windowsPath = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            return System.IO.Path.Combine(windowsPath, "SysWOW64");
        }

        /// <summary>
        /// Get the correct Program Files path based on specified architecture
        /// </summary>
        /// <param name="want64Bit">True for 64-bit Program Files, false for 32-bit</param>
        public static string GetProgramFilesPath(bool want64Bit)
        {
            if (want64Bit)
            {
                // 64-bit Program Files
                string? programFiles = Environment.GetEnvironmentVariable("ProgramW6432");
                if (!string.IsNullOrEmpty(programFiles))
                    return programFiles;
                    
                return Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
            }
            else
            {
                // 32-bit Program Files (x86)
                string? programFilesX86 = Environment.GetEnvironmentVariable("ProgramFiles(x86)");
                if (!string.IsNullOrEmpty(programFilesX86))
                    return programFilesX86;
                    
                // On 32-bit Windows, just return Program Files
                return Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
            }
        }

        #endregion

        #region Diagnostics

        /// <summary>
        /// Get diagnostic information about current architecture context
        /// </summary>
        public static string GetDiagnosticInfo()
        {
            return $"Process: {ProcessArchitecture}\n" +
                   $"IntPtr.Size: {IntPtr.Size} bytes\n" +
                   $"Is64BitProcess: {Is64BitProcess}\n" +
                   $"Is64BitOS: {Is64BitOperatingSystem}\n" +
                   $"IsWow64: {IsWow64}\n" +
                   $"System32: {GetSystem32Path()}\n" +
                   $"SysWOW64: {(Is64BitOperatingSystem ? GetSysWOW64Path() : "N/A")}\n" +
                   $"ProgramFiles(64): {GetProgramFilesPath(true)}\n" +
                   $"ProgramFiles(32): {GetProgramFilesPath(false)}";
        }

        #endregion
    }
}
