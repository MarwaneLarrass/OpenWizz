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

using System.Text;

namespace OpenWizz.UI.Helpers;

/// <summary>
/// Utility class to fix encoding issues where UTF-8 text was incorrectly 
/// interpreted as Windows-1252 (CP1252), resulting in corrupted characters
/// like "DÃ©sactivÃ©" instead of "Désactivé".
/// </summary>
public static class EncodingFixer
{
    private static bool _isInitialized;
    private static readonly object _lock = new();

    /// <summary>
    /// Initialize the encoding provider for Windows-1252 support in .NET Core/.NET 5+
    /// Must be called once at application startup.
    /// </summary>
    public static void Initialize()
    {
        if (_isInitialized) return;
        
        lock (_lock)
        {
            if (_isInitialized) return;
            
            // Register the code pages encoding provider to enable Windows-1252
            Encoding.RegisterProvider(CodePagesEncodingProvider.Instance);
            _isInitialized = true;
        }
    }

    /// <summary>
    /// Fix a string that was incorrectly encoded.
    /// Converts UTF-8 bytes that were misinterpreted as Windows-1252 back to proper UTF-8.
    /// </summary>
    /// <param name="corruptedText">The corrupted text (e.g., "DÃ©sactivÃ©")</param>
    /// <returns>The fixed text (e.g., "Désactivé")</returns>
    /// <example>
    /// string fixed = EncodingFixer.FixEncoding("DÃ©sactivÃ©"); // Returns "Désactivé"
    /// </example>
    public static string FixEncoding(string? corruptedText)
    {
        if (string.IsNullOrEmpty(corruptedText))
            return corruptedText ?? string.Empty;

        // Ensure encoding provider is registered
        Initialize();

        try
        {
            // Get the Windows-1252 encoding
            var windows1252 = Encoding.GetEncoding(1252);
            
            // Step 1: Convert the corrupted string to bytes using Windows-1252
            // This reverses the incorrect interpretation
            byte[] bytes = windows1252.GetBytes(corruptedText);
            
            // Step 2: Re-interpret those bytes as UTF-8 (which they actually are)
            string fixedText = Encoding.UTF8.GetString(bytes);
            
            return fixedText;
        }
        catch
        {
            // If conversion fails, return the original text
            return corruptedText;
        }
    }

    /// <summary>
    /// Check if a string appears to have encoding issues.
    /// Looks for common patterns of UTF-8 bytes misinterpreted as Windows-1252.
    /// </summary>
    /// <param name="text">The text to check</param>
    /// <returns>True if the text appears corrupted</returns>
    public static bool HasEncodingIssues(string? text)
    {
        if (string.IsNullOrEmpty(text))
            return false;

        // Common patterns of corrupted UTF-8 French accents when misread as CP1252:
        // é (C3 A9) -> Ã©
        // è (C3 A8) -> Ã¨
        // ê (C3 AA) -> Ãª
        // à (C3 A0) -> Ã 
        // ô (C3 B4) -> Ã´
        // û (C3 BB) -> Ã»
        // ç (C3 A7) -> Ã§
        // É (C3 89) -> Ã‰
        string[] corruptedPatterns = 
        [
            "Ã©", "Ã¨", "Ãª", "Ã ", "Ã´", "Ã»", "Ã§", "Ã¯", "Ã®", "Ã«",
            "Ã‰", "Ãˆ", "ÃŠ", "Ã€", "Ã‡", "Ã‹",
            "Ã±", "Ã³", "Ã­", "Ãº", "Ã¡", // Spanish
            "Ã¤", "Ã¶", "Ã¼", "ÃŸ" // German
        ];

        foreach (var pattern in corruptedPatterns)
        {
            if (text.Contains(pattern))
                return true;
        }

        return false;
    }

    /// <summary>
    /// Fix encoding in a file and save it.
    /// </summary>
    /// <param name="filePath">Path to the file</param>
    /// <returns>Number of fixes applied</returns>
    public static int FixFileEncoding(string filePath)
    {
        if (!System.IO.File.Exists(filePath))
            return 0;

        Initialize();

        string content = System.IO.File.ReadAllText(filePath, Encoding.UTF8);
        string original = content;

        // Apply common replacements
        var replacements = new Dictionary<string, string>
        {
            // French lowercase
            { "Ã©", "é" }, { "Ã¨", "è" }, { "Ãª", "ê" }, { "Ã ", "à" },
            { "Ã´", "ô" }, { "Ã»", "û" }, { "Ã§", "ç" }, { "Ã¯", "ï" },
            { "Ã®", "î" }, { "Ã«", "ë" }, { "Ã¼", "ü" },
            // French uppercase
            { "Ã‰", "É" }, { "Ãˆ", "È" }, { "ÃŠ", "Ê" }, { "Ã€", "À" },
            { "Ã‡", "Ç" }, { "Ã‹", "Ë" },
            // Spanish
            { "Ã±", "ñ" }, { "Ã³", "ó" }, { "Ã­", "í" }, { "Ãº", "ú" },
            { "Ã¡", "á" }, { "Ã'", "Ñ" }, { "\u00c3\u0093", "Ó" }, { "\u00c3\u008d", "Í" },
            { "Ãš", "Ú" },
            // German
            { "Ã¤", "ä" }, { "Ã¶", "ö" }, { "ÃŸ", "ß" }, { "Ã„", "Ä" },
            { "Ã–", "Ö" }, { "Ãœ", "Ü" }
        };

        int fixCount = 0;
        foreach (var (bad, good) in replacements)
        {
            if (content.Contains(bad))
            {
                int count = (content.Length - content.Replace(bad, "").Length) / bad.Length;
                content = content.Replace(bad, good);
                fixCount += count;
            }
        }

        if (fixCount > 0)
        {
            // Create backup
            System.IO.File.Copy(filePath, filePath + ".bak", true);
            // Save with UTF-8 BOM
            System.IO.File.WriteAllText(filePath, content, new UTF8Encoding(true));
        }

        return fixCount;
    }
}
