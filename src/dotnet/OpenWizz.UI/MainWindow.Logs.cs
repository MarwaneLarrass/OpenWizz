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

using Microsoft.Win32;
using System.Text;

namespace OpenWizz.UI;

public partial class MainWindow
{
    private readonly StringBuilder _logBuilder = new();

    internal enum JournalLogLevel
    {
        Info,
        Success,
        Warning,
        Error,
        Debug
    }

    private static string GetLogLevelLabel(JournalLogLevel level) => level switch
    {
        JournalLogLevel.Info => "INFO",
        JournalLogLevel.Success => "SUCCESS",
        JournalLogLevel.Warning => "WARN",
        JournalLogLevel.Error => "ERROR",
        JournalLogLevel.Debug => "DEBUG",
        _ => "INFO"
    };

    /// <summary>
    /// Appends a timestamped log entry and scrolls to the end
    /// </summary>
    internal void AppendLog(string message, JournalLogLevel level = JournalLogLevel.Info)
    {
        var timestamp = DateTime.Now.ToString("HH:mm:ss.fff");
        var line = $"[{timestamp}] [{GetLogLevelLabel(level)}] {message}\n";
        _logBuilder.Append(line);

        Dispatcher.BeginInvoke(() =>
        {
            if (LogsTextBox is not null)
            {
                LogsTextBox.AppendText(line);
                LogsTextBox.ScrollToEnd();
            }
        });
    }

    internal void LogInfo(string message) => AppendLog(message, JournalLogLevel.Info);
    internal void LogSuccess(string message) => AppendLog(message, JournalLogLevel.Success);
    internal void LogWarning(string message) => AppendLog(message, JournalLogLevel.Warning);
    internal void LogError(string message) => AppendLog(message, JournalLogLevel.Error);
    internal void LogDebug(string message) => AppendLog(message, JournalLogLevel.Debug);

    private void ClearLogs_Click(object sender, RoutedEventArgs e)
    {
        _logBuilder.Clear();
        if (LogsTextBox is not null)
        {
            LogsTextBox.Clear();
        }
    }

    private void CopyLogs_Click(object sender, RoutedEventArgs e)
    {
        var text = _logBuilder.ToString();
        if (!string.IsNullOrEmpty(text))
        {
            Clipboard.SetText(text);
            ShowSuccess(L("Shared.Common_Copied"));
        }
    }

    private void SaveLogs_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new SaveFileDialog
        {
            FileName = $"OpenWizz_Log_{DateTime.Now:yyyyMMdd_HHmmss}.txt",
            Filter = "Text files (*.txt)|*.txt|All files (*.*)|*.*",
            DefaultExt = ".txt"
        };

        if (dialog.ShowDialog() == true)
        {
            File.WriteAllText(dialog.FileName, _logBuilder.ToString(), Encoding.UTF8);
            ShowSuccess($"Log saved to {dialog.FileName}");
        }
    }
}
