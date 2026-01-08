// ============================================================================
// ComboBoxItemData.cs
// Helper class for rich ComboBox items with icons and subtitles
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

using System.Windows.Media;

namespace OpenWizz.UI.Helpers
{
    /// <summary>
    /// Data model for enhanced ComboBox items with icon and subtitle support
    /// </summary>
    public class ComboBoxItemData
    {
        /// <summary>
        /// Main display text
        /// </summary>
        public string Title { get; set; } = string.Empty;

        /// <summary>
        /// Optional subtitle (description)
        /// </summary>
        public string? Subtitle { get; set; }

        /// <summary>
        /// Icon character (Segoe MDL2 Assets font)
        /// </summary>
        public string? Icon { get; set; }

        /// <summary>
        /// Icon color (defaults to Primary color if null)
        /// </summary>
        public Brush? IconColor { get; set; }

        /// <summary>
        /// Tag/value associated with this item
        /// </summary>
        public object? Tag { get; set; }

        /// <summary>
        /// Whether this item has an icon
        /// </summary>
        public bool HasIcon => !string.IsNullOrEmpty(Icon);

        /// <summary>
        /// Whether this item has a subtitle
        /// </summary>
        public bool HasSubtitle => !string.IsNullOrEmpty(Subtitle);

        /// <summary>
        /// String representation (for display binding)
        /// </summary>
        public override string ToString() => Title;

        // Common MDL2 Icons for convenience
        public static class Icons
        {
            public const string Theme = "\uE790";          // Palette
            public const string ThemeLight = "\uE706";     // Sunny
            public const string ThemeDark = "\uE708";      // ClearNight
            public const string ThemeAuto = "\uE81C";      // AdjustHologram
            public const string Language = "\uE775";       // LocaleLanguage
            public const string Globe = "\uE774";          // Globe
            public const string Settings = "\uE713";       // Settings
            public const string Compression = "\uE8B7";    // ZipFolder
            public const string Security = "\uE72E";       // Permissions
            public const string Lock = "\uE72D";           // Lock
            public const string Filter = "\uE71C";         // Filter
            public const string All = "\uE8FD";            // CheckboxComposite
            public const string Active = "\uE73E";         // CheckMark
            public const string Inactive = "\uE897";       // CircleRing
            public const string Domain = "\uE910";         // ContactInfo
            public const string Local = "\uE77B";          // Contact
            public const string Disabled = "\uE711";       // Cancel
        }
    }
}
