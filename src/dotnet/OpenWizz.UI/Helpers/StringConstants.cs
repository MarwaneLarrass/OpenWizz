// ============================================================================
// Copyright (C) 2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY, without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

namespace OpenWizz.UI.Helpers;

/// <summary>
/// Centralized string constants used across the application
/// </summary>
public static class StringConstants
{
    // Legacy .wizz folder extension (used as a filename separator; current format is .wizz.zst)
    public const string WizzExtension = ".wizz";

    // Localization keys
    public const string MessageError = "Shared.Message_Error";
    public const string ProfilesDeleteFailed = "Profiles.Profiles_DeleteFailed";

    // Dictionary/Metadata keys
    public const string Format = "Format";

    // UI Element names - Validation
    public const string ValidationArchiveIcon = "ValidationArchiveIcon";
    public const string ValidationArchiveStatus = "ValidationArchiveStatus";
    public const string ValidationDiskIcon = "ValidationDiskIcon";
    public const string ValidationDiskStatus = "ValidationDiskStatus";
    public const string ValidationUserIcon = "ValidationUserIcon";
    public const string ValidationUserStatus = "ValidationUserStatus";

    // Resource/Brush keys
    public const string DangerBrush = "DangerBrush";
    public const string SuccessBrush = "SuccessBrush";

    // Status messages
    public const string StatusChecking = "Checking...";
    public const string Unknown = "Unknown";

    // DLL name
    public const string OpenWizzDll = "OpenWizz.dll";

    // Folder names
    public const string LanguagesFolder = "Languages";
}
