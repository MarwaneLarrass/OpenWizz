/*
    Copyright (C) 2024-2026 OpenWizz Contributors

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.
*/

using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Linq;
using System.Windows;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views
{
    /// <summary>
    /// View model for conflict items in the dialog
    /// </summary>
    public class ConflictItemViewModel : INotifyPropertyChanged
    {
        private string _action = "Undefined";

        public string RelativePath { get; set; } = string.Empty;
        public string SourcePath { get; set; } = string.Empty;
        public string DestinationPath { get; set; } = string.Empty;
        public ConflictType Type { get; set; }
        
        public ulong SourceSize { get; set; }
        public DateTimeOffset SourceModified { get; set; }
        public bool SourceIsDirectory { get; set; }
        
        public ulong DestSize { get; set; }
        public DateTimeOffset DestModified { get; set; }
        public bool DestIsDirectory { get; set; }

        public string SourceSizeFormatted => FormatSize(SourceSize);
        public string DestSizeFormatted => FormatSize(DestSize);
        public string SourceModifiedFormatted => SourceModified.LocalDateTime.ToString("g");
        public string DestModifiedFormatted => DestModified.LocalDateTime.ToString("g");

        public bool IsSourceNewer => SourceModified > DestModified;
        public bool IsSourceLarger => SourceSize > DestSize;

        public string Action
        {
            get => _action;
            set
            {
                if (_action != value)
                {
                    _action = value;
                    PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Action)));
                }
            }
        }

        public event PropertyChangedEventHandler? PropertyChanged;

        private static string FormatSize(ulong bytes)
        {
            string[] sizes = { "B", "KB", "MB", "GB", "TB" };
            int order = 0;
            double size = bytes;
            
            while (size >= 1024 && order < sizes.Length - 1)
            {
                order++;
                size /= 1024;
            }
            
            return $"{size:0.##} {sizes[order]}";
        }

        public static ConflictItemViewModel FromFileConflict(FileConflict conflict)
        {
            return new ConflictItemViewModel
            {
                RelativePath = conflict.RelativePath,
                SourcePath = conflict.SourcePath,
                DestinationPath = conflict.DestinationPath,
                Type = conflict.Type,
                SourceSize = conflict.SourceSize,
                SourceModified = conflict.SourceModifiedTime,
                SourceIsDirectory = conflict.SourceIsDirectory,
                DestSize = conflict.DestSize,
                DestModified = conflict.DestModifiedTime,
                DestIsDirectory = conflict.DestIsDirectory,
                Action = conflict.Action.ToString()
            };
        }

        public ConflictAction GetAction()
        {
            return Action switch
            {
                "Skip" => ConflictAction.Skip,
                "Overwrite" => ConflictAction.Overwrite,
                "KeepBoth" => ConflictAction.KeepBoth,
                "KeepNewer" => ConflictAction.KeepNewer,
                "KeepLarger" => ConflictAction.KeepLarger,
                "Merge" => ConflictAction.Merge,
                _ => ConflictAction.Undefined
            };
        }
    }

    /// <summary>
    /// Dialog for resolving file conflicts during import
    /// </summary>
    public partial class ConflictResolutionDialog : Window
    {
        private readonly ObservableCollection<ConflictItemViewModel> _conflicts = new();

        /// <summary>
        /// Gets the resolved conflicts
        /// </summary>
        public IReadOnlyList<ConflictItemViewModel> ResolvedConflicts => _conflicts;

        /// <summary>
        /// Gets whether the user applied the resolutions
        /// </summary>
        public bool Applied { get; private set; }

        public ConflictResolutionDialog()
        {
            InitializeComponent();
            ConflictsList.ItemsSource = _conflicts;
        }

        /// <summary>
        /// Set conflicts to display
        /// </summary>
        public void SetConflicts(ConflictSummary summary)
        {
            _conflicts.Clear();

            foreach (var conflict in summary.Conflicts)
            {
                _conflicts.Add(ConflictItemViewModel.FromFileConflict(conflict));
            }

            UpdateSummary();
            UpdateCounts();
        }

        /// <summary>
        /// Set conflicts from list
        /// </summary>
        public void SetConflicts(IEnumerable<FileConflict> conflicts)
        {
            _conflicts.Clear();

            foreach (var conflict in conflicts)
            {
                _conflicts.Add(ConflictItemViewModel.FromFileConflict(conflict));
            }

            UpdateSummary();
            UpdateCounts();
        }

        private void UpdateSummary()
        {
            int fileConflicts = _conflicts.Count(c => !c.SourceIsDirectory);
            int dirConflicts = _conflicts.Count(c => c.SourceIsDirectory);

            SummaryText.Text = $"{_conflicts.Count} conflicts found ({fileConflicts} files, {dirConflicts} folders). " +
                              "Choose how to handle each conflict.";
        }

        private void UpdateCounts()
        {
            int skip = _conflicts.Count(c => c.Action == "Skip");
            int overwrite = _conflicts.Count(c => c.Action == "Overwrite");
            int keepBoth = _conflicts.Count(c => c.Action == "KeepBoth" || 
                                                  c.Action == "KeepNewer" || 
                                                  c.Action == "KeepLarger");
            int undecided = _conflicts.Count(c => c.Action == "Undefined" || 
                                                   string.IsNullOrEmpty(c.Action));

            SkipCount.Text = skip.ToString();
            OverwriteCount.Text = overwrite.ToString();
            KeepBothCount.Text = keepBoth.ToString();
            UndecidedCount.Text = undecided.ToString();

            ApplyButton.IsEnabled = undecided == 0;
        }

        private void ApplyToAll(string action)
        {
            foreach (var conflict in _conflicts)
            {
                if (conflict.Action == "Undefined" || string.IsNullOrEmpty(conflict.Action))
                {
                    conflict.Action = action;
                }
            }
            UpdateCounts();
        }

        private void SkipAllButton_Click(object sender, RoutedEventArgs e)
        {
            foreach (var c in _conflicts) c.Action = "Skip";
            UpdateCounts();
        }

        private void OverwriteAllButton_Click(object sender, RoutedEventArgs e)
        {
            foreach (var c in _conflicts) c.Action = "Overwrite";
            UpdateCounts();
        }

        private void KeepBothAllButton_Click(object sender, RoutedEventArgs e)
        {
            foreach (var c in _conflicts) c.Action = "KeepBoth";
            UpdateCounts();
        }

        private void KeepNewerAllButton_Click(object sender, RoutedEventArgs e)
        {
            foreach (var c in _conflicts) c.Action = "KeepNewer";
            UpdateCounts();
        }

        private void CancelButton_Click(object sender, RoutedEventArgs e)
        {
            Applied = false;
            DialogResult = false;
            Close();
        }

        private void ApplyButton_Click(object sender, RoutedEventArgs e)
        {
            // Check for undecided
            int undecided = _conflicts.Count(c => c.Action == "Undefined" || 
                                                   string.IsNullOrEmpty(c.Action));
            if (undecided > 0)
            {
                ModernMessageBox.Show(
                    $"Please resolve all {undecided} remaining conflicts before applying.",
                    "Unresolved Conflicts",
                    ModernMessageBoxType.Warning,
                    ModernMessageBoxButtons.OK,
                    this);
                return;
            }

            Applied = true;
            DialogResult = true;
            Close();
        }

        /// <summary>
        /// Show dialog and get user's conflict resolutions
        /// </summary>
        public static List<(string RelativePath, ConflictAction Action)>? ShowDialog(
            Window owner,
            ConflictSummary summary)
        {
            var dialog = new ConflictResolutionDialog
            {
                Owner = owner
            };
            dialog.SetConflicts(summary);

            if (dialog.ShowDialog() == true && dialog.Applied)
            {
                return dialog.ResolvedConflicts
                    .Select(c => (c.RelativePath, c.GetAction()))
                    .ToList();
            }

            return null;
        }
    }
}
