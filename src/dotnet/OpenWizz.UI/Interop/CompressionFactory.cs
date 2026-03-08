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
using System.IO;
using System.Runtime.InteropServices;

namespace OpenWizz.UI.Interop;

/// <summary>
/// Factory for selecting compression algorithm based on library availability.
/// </summary>
public static class CompressionFactory
{
    private static bool? _zstdAvailable;
    private static readonly object _lockObj = new();

    /// <summary>
    /// Gets whether the Zstd library is available.
    /// </summary>
    public static bool IsZstdAvailable
    {
        get
        {
            if (_zstdAvailable.HasValue)
                return _zstdAvailable.Value;

            lock (_lockObj)
            {
                if (_zstdAvailable.HasValue)
                    return _zstdAvailable.Value;

                _zstdAvailable = CheckZstdAvailability();
                return _zstdAvailable.Value;
            }
        }
    }

    /// <summary>
    /// Gets the recommended compression algorithm based on library availability.
    /// Returns Zstd if available, otherwise Native.
    /// </summary>
    public static CompressionAlgo RecommendedAlgorithm =>
        IsZstdAvailable ? CompressionAlgo.Zstd : CompressionAlgo.Native;

    /// <summary>
    /// Gets the effective compression algorithm, falling back if necessary.
    /// </summary>
    /// <param name="requested">The requested algorithm</param>
    /// <returns>The effective algorithm (may differ if requested is unavailable)</returns>
    public static CompressionAlgo GetEffectiveAlgorithm(CompressionAlgo requested)
    {
        return requested switch
        {
            CompressionAlgo.Zstd when !IsZstdAvailable => CompressionAlgo.Native,
            _ => requested
        };
    }

    /// <summary>
    /// Maps the UI compression level to the Zstd compression level.
    /// </summary>
    /// <param name="level">UI compression level</param>
    /// <returns>Zstd compression level (1-22)</returns>
    public static int GetZstdLevel(CompressionLevel level)
    {
        return level switch
        {
            CompressionLevel.Low => 1,      // Fastest
            CompressionLevel.Normal => 3,   // Balanced
            CompressionLevel.High => 19,    // Best compression
            _ => 3
        };
    }

    /// <summary>
    /// Gets whether the compression level slider should be enabled in the UI.
    /// </summary>
    /// <param name="algorithm">Selected algorithm</param>
    /// <returns>True if level selection is meaningful for the algorithm</returns>
    public static bool IsLevelSelectionEnabled(CompressionAlgo algorithm)
    {
        // Level selection only matters for Zstd
        // Native (tar/ZIP) uses default level, Store has no compression
        return algorithm == CompressionAlgo.Zstd && IsZstdAvailable;
    }

    /// <summary>
    /// Gets a user-friendly description of the compression algorithm status.
    /// </summary>
    public static string GetStatusMessage()
    {
        if (IsZstdAvailable)
        {
            return "Zstd compression available - optimal performance enabled";
        }
        else
        {
            return "Zstd not found - using built-in ZIP compression. Install libzstd.dll for better performance.";
        }
    }

    /// <summary>
    /// Checks if the Zstd library DLL exists and can be loaded.
    /// </summary>
    private static bool CheckZstdAvailability()
    {
        string[] possibleNames = ["libzstd.dll", "zstd.dll"];
        string appDir = AppDomain.CurrentDomain.BaseDirectory;

        foreach (string dllName in possibleNames)
        {
            string dllPath = Path.Combine(appDir, dllName);
            if (!File.Exists(dllPath))
            {
                continue;
            }

            IntPtr handle = IntPtr.Zero;
            bool shouldFreeHandle = true;

            try
            {
                // Try to load the DLL to verify it's valid
                if (!NativeLibrary.TryLoad(dllPath, out handle) || handle == IntPtr.Zero)
                {
                    continue;
                }

                // Check for essential function
                if (NativeLibrary.TryGetExport(handle, "ZSTD_versionNumber", out _))
                {
                    // Keep it loaded for later use
                    shouldFreeHandle = false;
                    return true;
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"Failed to load {dllName}: {ex.Message}");
            }
            finally
            {
                // Free handle only if we didn't successfully validate the library
                if (shouldFreeHandle && handle != IntPtr.Zero)
                {
                    try
                    {
                        NativeLibrary.Free(handle);
                    }
                    catch
                    {
                        // Ignore free errors
                    }
                }
            }
        }

        return false;
    }

    /// <summary>
    /// Refreshes the Zstd availability check.
    /// Call this if the DLL might have been installed after startup.
    /// </summary>
    public static void RefreshAvailability()
    {
        lock (_lockObj)
        {
            _zstdAvailable = null;
        }
        // Trigger re-check
        _ = IsZstdAvailable;
    }
}
