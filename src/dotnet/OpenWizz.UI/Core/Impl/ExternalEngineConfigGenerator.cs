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
using System.Xml;

namespace OpenWizz.Core.Impl;

/// <summary>
/// Generates the <c>Transwiz.config</c> XML file that controls Transwiz.exe behavior.
/// </summary>
/// <remarks>
/// The config is written as UTF-8 without BOM, placed next to Transwiz.exe.
/// It must be regenerated before every operation because settings vary per run.
/// </remarks>
internal static class ExternalEngineConfigGenerator
{
    /// <summary>
    /// Generate and write the Transwiz.config XML file.
    /// </summary>
    /// <param name="config">Configuration values to encode.</param>
    /// <returns>Full path to the written config file.</returns>
    /// <exception cref="ArgumentNullException">If <paramref name="config"/> is null.</exception>
    /// <exception cref="InvalidOperationException">If the executable path is invalid.</exception>
    public static string GenerateConfigFile(ExternalEngineConfig config)
    {
        ArgumentNullException.ThrowIfNull(config);

        string exeDir = Path.GetDirectoryName(config.TranswizExePath)
            ?? throw new InvalidOperationException(
                $"Cannot determine directory for Transwiz.exe: {config.TranswizExePath}");

        string configPath = Path.Combine(exeDir, "Transwiz.config");
        string xml = BuildXml(config);

        // UTF-8 without BOM — Transwiz requires this exact encoding
        File.WriteAllText(configPath, xml, new UTF8Encoding(encoderShouldEmitUTF8Identifier: false));

        return configPath;
    }

    /// <summary>
    /// Build the XML string from the configuration record.
    /// </summary>
    internal static string BuildXml(ExternalEngineConfig config)
    {
        var settings = new XmlWriterSettings
        {
            Indent = true,
            IndentChars = "  ",
            Encoding = new UTF8Encoding(encoderShouldEmitUTF8Identifier: false),
            OmitXmlDeclaration = false
        };

        using var stringWriter = new Utf8StringWriter();
        using (var writer = XmlWriter.Create(stringWriter, settings))
        {
            writer.WriteStartDocument();
            writer.WriteStartElement("TranswizConfig");

            // Core mandatory settings
            WriteElement(writer, "Silent", config.Silent);
            WriteElement(writer, "NoReboot", config.NoReboot);

            // Exclusion rules — always exclude *.ost to prevent zlib crash
            foreach (string pattern in config.ExcludePatterns)
            {
                if (!string.IsNullOrWhiteSpace(pattern))
                {
                    writer.WriteElementString("Exclude", pattern);
                }
            }

            // Monolithic Zip64 archive (no multi-file spanning)
            WriteElement(writer, "Span", !config.SpanDisabled);

            // Overwrite strategy (conditional logic per spec)
            switch (config.OverwriteMode)
            {
                case ExternalEngineOverwriteMode.Overwrite:
                    WriteElement(writer, "OverWrite", true);
                    break;

                case ExternalEngineOverwriteMode.NonDestructive:
                    WriteElement(writer, "OverWrite", false);
                    WriteElement(writer, "NoRestore", true);
                    break;
            }

            // Target mapping
            if (!string.IsNullOrWhiteSpace(config.AssignTo))
            {
                writer.WriteElementString("AssignTo", config.AssignTo);
            }

            writer.WriteEndElement(); // </TranswizConfig>
            writer.WriteEndDocument();
        }

        return stringWriter.ToString();
    }

    private static void WriteElement(XmlWriter writer, string name, bool value)
    {
        writer.WriteElementString(name, value ? "True" : "False");
    }

    /// <summary>
    /// StringWriter that reports UTF-8 encoding instead of UTF-16.
    /// Required so XmlWriter emits encoding="utf-8" in the declaration.
    /// </summary>
    private sealed class Utf8StringWriter : StringWriter
    {
        public override Encoding Encoding => Encoding.UTF8;
    }
}
