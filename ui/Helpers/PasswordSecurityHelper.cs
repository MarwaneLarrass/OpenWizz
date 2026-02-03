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
using System.Security.Cryptography;

namespace OpenWizz.UI.Helpers;

/// <summary>
/// Provides secure password generation and memory clearing utilities.
/// Uses cryptographically secure random number generation.
/// </summary>
public static class PasswordSecurityHelper
{
    private const string PasswordChars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*";
    private const int DefaultPasswordLength = 16;

    /// <summary>
    /// Generates a cryptographically secure random password.
    /// </summary>
    /// <param name="length">Password length (default: 16 characters)</param>
    /// <returns>A secure random password string</returns>
    public static string GenerateSecurePassword(int length = DefaultPasswordLength)
    {
        ArgumentOutOfRangeException.ThrowIfLessThan(length, 8);
        ArgumentOutOfRangeException.ThrowIfGreaterThan(length, 128);

        return string.Create(length, PasswordChars, static (span, chars) =>
        {
            Span<byte> randomBytes = stackalloc byte[span.Length];
            RandomNumberGenerator.Fill(randomBytes);

            for (int i = 0; i < span.Length; i++)
            {
                span[i] = chars[randomBytes[i] % chars.Length];
            }
        });
    }

    /// <summary>
    /// Attempts to securely clear a password string from memory.
    /// Note: This is best-effort only - .NET strings are immutable and may have copies.
    /// The actual security comes from using SecureString for password storage.
    /// </summary>
    /// <param name="password">Reference to the password string to clear</param>
    public static void ClearFromMemory(ref string? password)
    {
        if (password == null)
        {
            return;
        }

        try
        {
            // Best-effort overwrite of string characters
            // This modifies the string in place (unsafe but necessary for security)
            unsafe
            {
                fixed (char* ptr = password)
                {
                    for (int i = 0; i < password.Length; i++)
                    {
                        ptr[i] = '\0';
                    }
                }
            }
        }
        catch
        {
            // Ignore if unable to clear - this is best-effort
        }
        finally
        {
            password = null;
        }
    }
}
