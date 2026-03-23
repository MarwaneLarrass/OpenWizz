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

using System.Text.RegularExpressions;
using OpenWizz.Core;

namespace OpenWizz.UI.Helpers;

/// <summary>
/// Parses the log file produced by Transwiz.exe (<c>/LOG</c> parameter)
/// to validate operation success and extract error/warning lines.
/// </summary>
internal static partial class ExternalEngineLogParser
{
    // Confirmation string that Transwiz writes on successful SID translation
    private const string MergeCompleteMarker = "Merge complete!";

    /// <summary>
    /// Parse a Transwiz log file and return structured analysis.
    /// Returns an empty analysis if the file doesn't exist or can't be read.
    /// </summary>
    /// <param name="logFilePath">Full path to the log file.</param>
    public static ExternalEngineLogAnalysis Parse(string logFilePath)
    {
        if (string.IsNullOrWhiteSpace(logFilePath) || !File.Exists(logFilePath))
        {
            return new ExternalEngineLogAnalysis();
        }

        try
        {
            return ParseLines(File.ReadAllLines(logFilePath));
        }
        catch (IOException ex)
        {
            Debug.WriteLine($"[ExternalEngineLogParser] Cannot read log file: {ex.Message}");
            return new ExternalEngineLogAnalysis();
        }
        catch (UnauthorizedAccessException ex)
        {
            Debug.WriteLine($"[ExternalEngineLogParser] Access denied to log file: {ex.Message}");
            return new ExternalEngineLogAnalysis();
        }
    }

    /// <summary>
    /// Parse an array of log lines (testable without disk I/O).
    /// </summary>
    internal static ExternalEngineLogAnalysis ParseLines(string[] lines)
    {
        ArgumentNullException.ThrowIfNull(lines);

        bool mergeCompleted = false;
        var errorLines = new List<string>();
        var warningLines = new List<string>();

        foreach (string line in lines)
        {
            if (string.IsNullOrWhiteSpace(line))
            {
                continue;
            }

            // Check for the SID merge success marker
            if (!mergeCompleted && line.Contains(MergeCompleteMarker, StringComparison.OrdinalIgnoreCase))
            {
                mergeCompleted = true;
            }

            // Detect error lines (Transwiz prefixes errors with "Error:" or "ERROR")
            if (ErrorLineRegex().IsMatch(line))
            {
                errorLines.Add(line.Trim());
            }
            // Detect warning lines
            else if (WarningLineRegex().IsMatch(line))
            {
                warningLines.Add(line.Trim());
            }
        }

        return new ExternalEngineLogAnalysis
        {
            MergeCompleted = mergeCompleted,
            ErrorLines = errorLines,
            WarningLines = warningLines,
            TotalLinesParsed = lines.Length
        };
    }

    [GeneratedRegex(@"(?i)^.*\b(error|failed|failure|exception)\b.*$")]
    private static partial Regex ErrorLineRegex();

    [GeneratedRegex(@"(?i)^.*\b(warning|warn|skipped|skipping)\b.*$")]
    private static partial Regex WarningLineRegex();
}
