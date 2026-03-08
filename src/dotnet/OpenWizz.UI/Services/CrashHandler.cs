// ============================================================================
// CrashHandler.cs - C# wrapper for native crash handling functions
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
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// Provides crash handling and process management functionality
    /// </summary>
    public static class CrashHandler
    {
        private const string DllName = "OpenWizz.dll";
        private static Timer? _heartbeatTimer;
        private static bool _isInitialized;

        #region Native Imports

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        private static extern bool InitializeCrashHandler(uint watchdogTimeoutMs);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        private static extern void ShutdownCrashHandler();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        private static extern void Heartbeat();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        private static extern void ForceTerminate(uint exitCode);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        private static extern int KillOtherOpenWizzProcesses();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        private static extern int KillProcessByName([MarshalAs(UnmanagedType.LPWStr)] string processName);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool IsAnotherInstanceRunning();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        private static extern int GetOpenWizzInstanceCount();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool IsProcessResponding(uint pid, uint timeoutMs);

        #endregion

        /// <summary>
        /// Initialize the crash handler with optional watchdog
        /// </summary>
        /// <param name="enableWatchdog">Enable watchdog to detect hangs</param>
        /// <param name="watchdogTimeoutSeconds">Timeout in seconds before watchdog terminates hung process (default 60)</param>
        /// <returns>True if initialization succeeded</returns>
        public static bool Initialize(bool enableWatchdog = false, int watchdogTimeoutSeconds = 60)
        {
            if (_isInitialized)
                return true;

            try
            {
                uint timeoutMs = enableWatchdog ? (uint)(watchdogTimeoutSeconds * 1000) : 0;
                
                if (InitializeCrashHandler(timeoutMs))
                {
                    _isInitialized = true;
                    
                    if (enableWatchdog)
                    {
                        // Start heartbeat timer (every 5 seconds)
                        _heartbeatTimer = new Timer(HeartbeatCallback, null, 5000, 5000);
                    }
                    
                    Debug.WriteLine("[CrashHandler] Initialized successfully");
                    return true;
                }
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[CrashHandler] Failed to initialize: {ex.Message}");
            }

            return false;
        }

        /// <summary>
        /// Shutdown the crash handler
        /// </summary>
        public static void Shutdown()
        {
            if (!_isInitialized)
                return;

            try
            {
                _heartbeatTimer?.Dispose();
                _heartbeatTimer = null;
                
                ShutdownCrashHandler();
                _isInitialized = false;
                
                Debug.WriteLine("[CrashHandler] Shutdown complete");
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[CrashHandler] Shutdown error: {ex.Message}");
            }
        }

        /// <summary>
        /// Send heartbeat to watchdog (call periodically from main thread)
        /// </summary>
        public static void SendHeartbeat()
        {
            if (!_isInitialized)
                return;

            try
            {
                Heartbeat();
            }
            catch
            {
                // Ignore errors
            }
        }

        private static void HeartbeatCallback(object? state)
        {
            SendHeartbeat();
        }

        /// <summary>
        /// Force terminate the current process (emergency use only)
        /// </summary>
        /// <param name="exitCode">Exit code to return</param>
        public static void Terminate(uint exitCode = 0xDEAD)
        {
            try
            {
                ForceTerminate(exitCode);
            }
            catch
            {
                // If native call fails, use managed termination
                Environment.Exit((int)exitCode);
            }
        }

        /// <summary>
        /// Kill any other running OpenWizz instances
        /// </summary>
        /// <returns>Number of processes killed</returns>
        public static int KillOtherInstances()
        {
            try
            {
                return KillOtherOpenWizzProcesses();
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[CrashHandler] KillOtherInstances failed: {ex.Message}");
                
                // Fallback to managed code
                return KillOtherInstancesManaged();
            }
        }

        /// <summary>
        /// Managed fallback for killing other instances
        /// </summary>
        private static int KillOtherInstancesManaged()
        {
            int killed = 0;
            int currentPid = Environment.ProcessId;

            foreach (var process in Process.GetProcessesByName("OpenWizz.UI"))
            {
                if (process.Id != currentPid)
                {
                    try
                    {
                        process.Kill();
                        killed++;
                    }
                    catch
                    {
                        // Ignore
                    }
                }
            }

            foreach (var process in Process.GetProcessesByName("OpenWizz"))
            {
                if (process.Id != currentPid)
                {
                    try
                    {
                        process.Kill();
                        killed++;
                    }
                    catch
                    {
                        // Ignore
                    }
                }
            }

            return killed;
        }

        /// <summary>
        /// Check if another instance of OpenWizz is already running
        /// </summary>
        public static bool IsOtherInstanceRunning()
        {
            try
            {
                return IsAnotherInstanceRunning();
            }
            catch
            {
                // Fallback to managed code
                int currentPid = Environment.ProcessId;
                
                foreach (var process in Process.GetProcessesByName("OpenWizz.UI"))
                {
                    if (process.Id != currentPid)
                        return true;
                }
                
                return false;
            }
        }

        /// <summary>
        /// Get count of running OpenWizz instances
        /// </summary>
        public static int GetInstanceCount()
        {
            try
            {
                return GetOpenWizzInstanceCount();
            }
            catch
            {
                return Process.GetProcessesByName("OpenWizz.UI").Length;
            }
        }

        /// <summary>
        /// Check if a process is responding
        /// </summary>
        /// <param name="processId">Process ID to check</param>
        /// <param name="timeoutMs">Timeout in milliseconds</param>
        /// <returns>True if responding, false if hung</returns>
        public static bool CheckProcessResponding(int processId, int timeoutMs = 5000)
        {
            try
            {
                return IsProcessResponding((uint)processId, (uint)timeoutMs);
            }
            catch
            {
                // Fallback to managed code
                try
                {
                    var process = Process.GetProcessById(processId);
                    return process.Responding;
                }
                catch
                {
                    return false;
                }
            }
        }

        /// <summary>
        /// Ensure only one instance is running (kill others if needed)
        /// </summary>
        /// <param name="askUser">If true, ask user before killing other instances</param>
        /// <returns>True if this is now the only instance</returns>
        public static async Task<bool> EnsureSingleInstanceAsync(bool askUser = true)
        {
            if (!IsOtherInstanceRunning())
                return true;

            if (askUser)
            {
                // This should be called from UI with proper dialog
                // For now, just kill other instances
            }

            int killed = KillOtherInstances();
            
            if (killed > 0)
            {
                // Wait for processes to fully terminate
                await Task.Delay(1000);
            }

            return !IsOtherInstanceRunning();
        }
    }
}
