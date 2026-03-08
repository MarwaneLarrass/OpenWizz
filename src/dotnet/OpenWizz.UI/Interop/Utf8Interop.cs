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
using System.Runtime.InteropServices;
using System.Text;

namespace OpenWizz.UI.Interop;

/// <summary>
/// Helper methods for UTF-8 string interop with native code.
/// Use these when C++ returns UTF-8 encoded char* strings.
/// </summary>
public static class Utf8Interop
{
    /// <summary>
    /// Converts a pointer to a null-terminated UTF-8 string to a C# string.
    /// Use this when C++ returns char* containing UTF-8 encoded text.
    /// </summary>
    /// <param name="ptr">Pointer to null-terminated UTF-8 string</param>
    /// <returns>Decoded C# string, or empty string if pointer is null</returns>
    /// <example>
    /// // C++ exports: const char* GetMessage(); // Returns UTF-8
    /// // C#:
    /// IntPtr ptr = NativeMethods.GetMessage();
    /// string message = Utf8Interop.PtrToStringUtf8(ptr);
    /// </example>
    public static string PtrToStringUtf8(IntPtr ptr)
    {
        if (ptr == IntPtr.Zero)
            return string.Empty;

        // Find the null terminator to determine string length
        int length = 0;
        while (Marshal.ReadByte(ptr, length) != 0)
        {
            length++;
            // Safety limit to prevent infinite loop on malformed data
            if (length > 1024 * 1024) // 1MB max
            {
                throw new InvalidOperationException("UTF-8 string exceeds maximum allowed length");
            }
        }

        if (length == 0)
            return string.Empty;

        // Copy bytes and decode as UTF-8
        byte[] buffer = new byte[length];
        Marshal.Copy(ptr, buffer, 0, length);
        return Encoding.UTF8.GetString(buffer);
    }

    /// <summary>
    /// Converts a pointer to a UTF-8 string with known length to a C# string.
    /// Use this when the length is known (e.g., from a separate length parameter).
    /// </summary>
    /// <param name="ptr">Pointer to UTF-8 string data</param>
    /// <param name="length">Length of the string in bytes (excluding null terminator)</param>
    /// <returns>Decoded C# string, or empty string if pointer is null or length is 0</returns>
    public static string PtrToStringUtf8(IntPtr ptr, int length)
    {
        if (ptr == IntPtr.Zero || length <= 0)
            return string.Empty;

        byte[] buffer = new byte[length];
        Marshal.Copy(ptr, buffer, 0, length);
        return Encoding.UTF8.GetString(buffer);
    }

    /// <summary>
    /// Converts a C# string to a null-terminated UTF-8 byte array.
    /// Useful for passing strings to C++ functions that expect UTF-8 char*.
    /// </summary>
    /// <param name="value">String to convert</param>
    /// <returns>Null-terminated UTF-8 byte array</returns>
    public static byte[] StringToUtf8Bytes(string? value)
    {
        if (string.IsNullOrEmpty(value))
            return [0]; // Just null terminator

        byte[] utf8Bytes = Encoding.UTF8.GetBytes(value);
        byte[] result = new byte[utf8Bytes.Length + 1]; // +1 for null terminator
        Array.Copy(utf8Bytes, result, utf8Bytes.Length);
        result[^1] = 0; // Null terminator
        return result;
    }

    /// <summary>
    /// Allocates a native UTF-8 string that can be passed to C++.
    /// The caller must free this memory using FreeUtf8String().
    /// </summary>
    /// <param name="value">String to convert and allocate</param>
    /// <returns>Pointer to allocated UTF-8 string, must be freed with FreeUtf8String()</returns>
    public static IntPtr AllocUtf8String(string? value)
    {
        byte[] bytes = StringToUtf8Bytes(value);
        IntPtr ptr = Marshal.AllocHGlobal(bytes.Length);
        Marshal.Copy(bytes, 0, ptr, bytes.Length);
        return ptr;
    }

    /// <summary>
    /// Frees a native UTF-8 string allocated with AllocUtf8String().
    /// </summary>
    /// <param name="ptr">Pointer to free</param>
    public static void FreeUtf8String(IntPtr ptr)
    {
        if (ptr != IntPtr.Zero)
        {
            Marshal.FreeHGlobal(ptr);
        }
    }

    /// <summary>
    /// Converts a potentially misencoded string (UTF-8 bytes interpreted as Windows-1252) 
    /// back to proper UTF-8.
    /// Use this to fix strings that were incorrectly marshaled as ANSI.
    /// </summary>
    /// <param name="garbledString">String with encoding issues (e.g., "AvancÃ©")</param>
    /// <returns>Properly decoded UTF-8 string (e.g., "Avancé")</returns>
    public static string FixMisdecodedUtf8(string garbledString)
    {
        if (string.IsNullOrEmpty(garbledString))
            return string.Empty;

        try
        {
            // Get the bytes as Windows-1252 interpreted them
            Encoding windows1252 = Encoding.GetEncoding(1252);
            byte[] originalBytes = windows1252.GetBytes(garbledString);
            
            // Re-decode as UTF-8
            return Encoding.UTF8.GetString(originalBytes);
        }
        catch
        {
            // If conversion fails, return original
            return garbledString;
        }
    }
}
