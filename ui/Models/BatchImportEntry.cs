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

using CommunityToolkit.Mvvm.ComponentModel;

namespace OpenWizz.UI.Models;

/// <summary>
/// Represents a single batch import entry with archive path and target username
/// </summary>
public partial class BatchImportEntry : ObservableObject
{
    /// <summary>
    /// Full path to the archive file
    /// </summary>
    [ObservableProperty]
    private string _filePath = string.Empty;

    /// <summary>
    /// Target username for this import
    /// </summary>
    [ObservableProperty]
    private string _targetUsername = string.Empty;

    /// <summary>
    /// Display name (file name without full path)
    /// </summary>
    public string FileName => System.IO.Path.GetFileName(FilePath);

    /// <summary>
    /// Derives a default target username from the archive file name
    /// E.g., "marwane.elarrass.wizz.zst" → "marwane.elarrass"
    /// </summary>
    public static string DeriveUsername(string archivePath)
    {
        var name = System.IO.Path.GetFileName(archivePath);
        
        // Strip known extensions: .wizz.zst, .wizz.7z, .wizz, .zip, .7z
        if (name.EndsWith(".wizz.zst", System.StringComparison.OrdinalIgnoreCase))
            name = name[..^".wizz.zst".Length];
        else if (name.EndsWith(".wizz.7z", System.StringComparison.OrdinalIgnoreCase))
            name = name[..^".wizz.7z".Length];
        else if (name.EndsWith(".wizz", System.StringComparison.OrdinalIgnoreCase))
            name = name[..^".wizz".Length];
        else if (name.EndsWith(".zip", System.StringComparison.OrdinalIgnoreCase))
            name = name[..^".zip".Length];
        else if (name.EndsWith(".7z", System.StringComparison.OrdinalIgnoreCase))
            name = name[..^".7z".Length];
        else if (name.EndsWith(".zst", System.StringComparison.OrdinalIgnoreCase))
            name = name[..^".zst".Length];

        return name;
    }
}
