// ============================================================================
// SecurityService.cs
// Provides password hashing (PBKDF2-SHA256, equivalent to ASP.NET Core
// PasswordHasher<T>), verification, Active Directory detection, and
// Windows Hello biometric integration.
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

using System.Runtime.Versioning;
using System.Security.Cryptography;
using System.Security.Principal;

namespace OpenWizz.UI.Services;

/// <summary>
/// Singleton service that handles password hashing / verification
/// (PBKDF2-SHA256), Active Directory detection, and Windows Hello.
/// </summary>
public sealed class SecurityService
{
    // PBKDF2 parameters — same strength as ASP.NET Core PasswordHasher V3
    private const int SaltSize = 16;
    private const int KeySize = 32;
    private const int Iterations = 100_000;
    private const byte FormatVersion = 0x01;
    private static readonly HashAlgorithmName _hashAlgorithm = HashAlgorithmName.SHA256;

    private static readonly Lazy<SecurityService> _lazyInstance = new(() => new SecurityService());

    /// <summary>
    /// Singleton accessor.
    /// </summary>
    public static SecurityService Instance => _lazyInstance.Value;

    private SecurityService() { }

    // =====================================================================
    // Active Directory detection
    // =====================================================================

    /// <summary>
    /// Returns <c>true</c> when the current Windows session belongs to a
    /// domain (Active Directory) account.  Domain-joined users cannot set a
    /// local application password — it is managed by AD.
    /// </summary>
    public static bool IsDomainAccount()
    {
        try
        {
            using var identity = WindowsIdentity.GetCurrent();
            var name = identity.Name;

            if (name.Contains('\\'))
            {
                var domain = name.Split('\\')[0];
                return !string.Equals(domain, Environment.MachineName, StringComparison.OrdinalIgnoreCase);
            }

            return false;
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[SecurityService] AD detection failed: {ex.Message}");
            return false;
        }
    }

    // =====================================================================
    // Password hashing  (PBKDF2-SHA256)
    // =====================================================================

    /// <summary>
    /// Hashes <paramref name="password"/> using PBKDF2-SHA256 with a
    /// cryptographically random salt.
    /// </summary>
    /// <returns>Base64 string: version(1) + salt(16) + key(32).</returns>
    public static string HashPassword(string password)
    {
        ArgumentNullException.ThrowIfNull(password);

        var salt = RandomNumberGenerator.GetBytes(SaltSize);
        var key = Rfc2898DeriveBytes.Pbkdf2(password, salt, Iterations, _hashAlgorithm, KeySize);

        // Format: version(1) + salt(16) + derivedKey(32)
        var result = new byte[1 + SaltSize + KeySize];
        result[0] = FormatVersion;
        Buffer.BlockCopy(salt, 0, result, 1, SaltSize);
        Buffer.BlockCopy(key, 0, result, 1 + SaltSize, KeySize);

        return Convert.ToBase64String(result);
    }

    /// <summary>
    /// Constant-time verification of <paramref name="password"/> against
    /// <paramref name="storedHash"/>.
    /// </summary>
    public static bool VerifyPassword(string password, string storedHash)
    {
        ArgumentNullException.ThrowIfNull(password);
        if (string.IsNullOrWhiteSpace(storedHash))
        {
            return false;
        }

        try
        {
            var decoded = Convert.FromBase64String(storedHash);
            if (decoded.Length != 1 + SaltSize + KeySize || decoded[0] != FormatVersion)
            {
                return false;
            }

            var salt = new byte[SaltSize];
            var storedKey = new byte[KeySize];
            Buffer.BlockCopy(decoded, 1, salt, 0, SaltSize);
            Buffer.BlockCopy(decoded, 1 + SaltSize, storedKey, 0, KeySize);

            var computedKey = Rfc2898DeriveBytes.Pbkdf2(password, salt, Iterations, _hashAlgorithm, KeySize);
            return CryptographicOperations.FixedTimeEquals(computedKey, storedKey);
        }
        catch (FormatException)
        {
            return false;
        }
    }

    // =====================================================================
    // Initialize / change security
    // =====================================================================

    /// <summary>
    /// Hashes the password and persists the credential asynchronously.
    /// </summary>
    public static async Task<bool> InitializeSecurityAsync(string password)
    {
        ArgumentNullException.ThrowIfNull(password);

        return await Task.Run(() =>
        {
            try
            {
                var hash = HashPassword(password);
                var settings = AppSettings.Load();
                settings.PasswordHash = hash;
                settings.SecurityInitialized = true;
                settings.Save();

                Debug.WriteLine("[SecurityService] Security initialized successfully");
                return true;
            }
            catch (Exception ex)
            {
                Debug.WriteLine($"[SecurityService] InitializeSecurity failed: {ex.Message}");
                return false;
            }
        });
    }

    /// <summary>
    /// Builds an immutable <see cref="UserCredential"/> snapshot for the
    /// current user.
    /// </summary>
    public static UserCredential BuildCredential(string passwordHash, bool windowsHelloEnabled)
    {
        return new UserCredential
        {
            PasswordHash = passwordHash,
            CreatedAtUtc = DateTime.UtcNow,
            IsDomainAccount = IsDomainAccount(),
            WindowsHelloEnabled = windowsHelloEnabled
        };
    }

    // =====================================================================
    // Password-strength helper
    // =====================================================================

    /// <summary>
    /// Returns a strength score 0-100 for <paramref name="password"/>.
    /// </summary>
    public static int EvaluatePasswordStrength(string password)
    {
        if (string.IsNullOrEmpty(password))
        {
            return 0;
        }

        int score = 0;

        // Length
        if (password.Length >= 8)
        { score += 25; }
        if (password.Length >= 12)
        { score += 15; }
        if (password.Length >= 16)
        { score += 10; }

        // Character classes
        if (password.Any(char.IsUpper))
        { score += 15; }
        if (password.Any(char.IsLower))
        { score += 10; }
        if (password.Any(char.IsDigit))
        { score += 15; }
        if (password.Any(c => !char.IsLetterOrDigit(c)))
        { score += 10; }

        return Math.Min(score, 100);
    }

    // =====================================================================
    // Windows Hello (biometric)
    // =====================================================================

    /// <summary>
    /// Checks whether Windows Hello is available on this device.
    /// </summary>
    [SupportedOSPlatform("windows10.0.17763.0")]
    public static async Task<bool> IsWindowsHelloAvailableAsync()
    {
        try
        {
            var availability = await Windows.Security.Credentials.UI.UserConsentVerifier.CheckAvailabilityAsync();
            return availability == Windows.Security.Credentials.UI.UserConsentVerifierAvailability.Available;
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[SecurityService] Windows Hello availability check failed: {ex.Message}");
            return false;
        }
    }

    /// <summary>
    /// Requests a Windows Hello verification prompt tied to the given
    /// window handle.  For WPF, obtain the handle with
    /// <c>new WindowInteropHelper(window).Handle</c>.
    /// </summary>
    [SupportedOSPlatform("windows10.0.17763.0")]
    public static async Task<bool> VerifyWithWindowsHelloAsync(nint windowHandle, string message)
    {
        try
        {
            var result = await Windows.Security.Credentials.UI.UserConsentVerifierInterop
                .RequestVerificationForWindowAsync(windowHandle, message);

            return result == Windows.Security.Credentials.UI.UserConsentVerificationResult.Verified;
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"[SecurityService] Windows Hello verification failed: {ex.Message}");
            return false;
        }
    }

    /// <summary>
    /// Enables or disables Windows Hello in the application settings.
    /// </summary>
    [SupportedOSPlatform("windows10.0.17763.0")]
    public static async Task<bool> SetWindowsHelloEnabledAsync(bool enabled, nint windowHandle)
    {
        if (enabled)
        {
            // Verify the user's identity before enabling
            bool verified = await VerifyWithWindowsHelloAsync(windowHandle,
                "Verify your identity to enable Windows Hello");
            if (!verified)
            {
                return false;
            }
        }

        var settings = AppSettings.Load();
        settings.WindowsHelloEnabled = enabled;
        settings.Save();

        Debug.WriteLine($"[SecurityService] Windows Hello {(enabled ? "enabled" : "disabled")}");
        return true;
    }
}
