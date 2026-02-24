// ============================================================================
// UserCredential.cs
// Stores user credential information. Only the hash is persisted, never the
// plain-text password.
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

namespace OpenWizz.UI.Models;

/// <summary>
/// Immutable credential record. Only the PBKDF2 hash is stored — the
/// plain-text password is never persisted.
/// </summary>
public sealed record UserCredential
{
    /// <summary>
    /// Base64-encoded PBKDF2-SHA256 hash (version byte + salt + derived key).
    /// </summary>
    public string PasswordHash { get; init; } = string.Empty;

    /// <summary>
    /// UTC timestamp when the credential was first created.
    /// </summary>
    public DateTime CreatedAtUtc { get; init; } = DateTime.UtcNow;

    /// <summary>
    /// UTC timestamp of the last password change, if any.
    /// </summary>
    public DateTime? LastModifiedAtUtc { get; init; }

    /// <summary>
    /// Whether the current Windows session is a domain (AD) account.
    /// When true the password is managed by Active Directory and cannot be
    /// set inside the application.
    /// </summary>
    public bool IsDomainAccount { get; init; }

    /// <summary>
    /// Whether Windows Hello biometric authentication is enabled as an
    /// alternative to the password.
    /// </summary>
    public bool WindowsHelloEnabled { get; init; }
}
