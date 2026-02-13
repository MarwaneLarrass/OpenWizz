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
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using OpenWizz.UI.Resources;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Views
{
    #region View Models

    public class FolderNodeViewModel
    {
        public string Name { get; set; } = string.Empty;
        public string FullPath { get; set; } = string.Empty;
        public int FileCount { get; set; }
        public ulong TotalSize { get; set; }
        public ObservableCollection<FolderNodeViewModel> Subfolders { get; } = new();
        public List<FileEntryViewModel> Files { get; } = new();
    }

    public class FileEntryViewModel
    {
        public string Path { get; set; } = string.Empty;
        public string Name { get; set; } = string.Empty;
        public ulong Size { get; set; }
        public DateTimeOffset Modified { get; set; }
        public bool IsDirectory { get; set; }
        public bool IsEncrypted { get; set; }

        public string Icon => IsDirectory ? "📁" : GetFileIcon(Name);
        public string SizeFormatted => IsDirectory ? "" : FormatSize(Size);
        public string ModifiedFormatted => Modified.LocalDateTime.ToString("g");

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

        private static string GetFileIcon(string filename)
        {
            string ext = System.IO.Path.GetExtension(filename).ToLowerInvariant();
            return ext switch
            {
                ".txt" or ".log" or ".md" => "📝",
                ".doc" or ".docx" or ".rtf" => "📄",
                ".xls" or ".xlsx" or ".csv" => "📊",
                ".pdf" => "📕",
                ".jpg" or ".jpeg" or ".png" or ".gif" or ".bmp" => "🖼️",
                ".mp3" or ".wav" or ".flac" or ".aac" => "🎵",
                ".mp4" or ".avi" or ".mkv" or ".mov" => "🎬",
                ".zip" or ".rar" or ".7z" or ".tar" or ".gz" => "📦",
                ".exe" or ".msi" => "⚙️",
                ".dll" or ".sys" => "🔧",
                ".lnk" => "🔗",
                ".dat" or ".db" or ".sqlite" => "💾",
                _ => "📄"
            };
        }
    }

    #endregion

    /// <summary>
    /// Dialog for previewing archive contents
    /// </summary>
    public partial class ArchivePreviewDialog : Window
    {
        private readonly AdvancedArchiveService _archiveService = new();
        private readonly LocalizationManager _loc = LocalizationManager.Instance;
        private string _archivePath = string.Empty;
        private List<ArchivePreviewEntry> _allEntries = new();
        private FolderNodeViewModel _rootFolder = new();

        public ArchivePreviewDialog()
        {
            InitializeComponent();
        }

        /// <summary>
        /// Load archive and display preview
        /// </summary>
        public async Task LoadArchiveAsync(string archivePath)
        {
            _archivePath = archivePath;
            ArchiveNameText.Text = System.IO.Path.GetFileName(archivePath);
            LoadingIndicator.Visibility = Visibility.Visible;

            try
            {
                // Run summary retrieval with timeout to avoid hanging on native calls
                using var summaryCts = new System.Threading.CancellationTokenSource(TimeSpan.FromSeconds(10));
                try
                {
                    var summary = await Task.Run(
                        () => _archiveService.GetArchiveSummary(archivePath),
                        summaryCts.Token);
                    if (summary != null)
                    {
                        UpdateSummaryDisplay(summary);
                    }
                }
                catch (OperationCanceledException)
                {
                    System.Diagnostics.Debug.WriteLine("[ArchivePreviewDialog] Summary retrieval timed out");
                }

                // Load full preview entries
                await LoadEntriesAsync();
            }
            finally
            {
                LoadingIndicator.Visibility = Visibility.Collapsed;
            }
        }

        private void UpdateSummaryDisplay(ArchivePreviewSummary summary)
        {
            ProfileNameText.Text = $"{_loc["Shared.Dialog_ArchivePreview_Profile"]} {summary.ProfileName}";
            ArchiveSizeText.Text = FormatSize(summary.ArchiveSize);
            UncompressedSizeText.Text = FormatSize(summary.UncompressedSize);
            
            if (summary.CompressionRatio > 0)
            {
                double savings = (1 - summary.CompressionRatio) * 100;
                CompressionRatioText.Text = $"{savings:0}%";
            }
            else
            {
                CompressionRatioText.Text = "N/A";
            }

            FileCountText.Text = summary.FileCount.ToString("N0");
            FolderCountText.Text = summary.DirectoryCount.ToString("N0");
            FormatIndicator.Text = $"Format: {summary.ArchiveType}";

            EncryptedIndicator.Visibility = summary.IsEncrypted 
                ? Visibility.Visible 
                : Visibility.Collapsed;
        }

        private async Task LoadEntriesAsync()
        {
            try
            {
                using var entriesCts = new System.Threading.CancellationTokenSource(TimeSpan.FromSeconds(15));
                _allEntries = await Task.Run(
                    () => _archiveService.GetArchiveEntriesAsync(_archivePath),
                    entriesCts.Token);

                if (_allEntries.Count > 0)
                {
                    BuildFolderTree();
                    ShowFolderContents(_rootFolder);
                    FileListEmptyState.Visibility = Visibility.Collapsed;
                    FolderTreeEmptyState.Visibility = Visibility.Collapsed;
                }
                else
                {
                    ShowEmptyState();
                }
            }
            catch (OperationCanceledException)
            {
                System.Diagnostics.Debug.WriteLine("[ArchivePreviewDialog] Entries retrieval timed out");
                ShowEmptyState();
            }
            catch (Exception ex)
            {
                ModernMessageBox.Show(
                    string.Format(_loc["Shared.Dialog_ArchivePreview_LoadFailed"], ex.Message),
                    _loc["Shared.Common_Error"],
                    ModernMessageBoxType.Error,
                    ModernMessageBoxButtons.OK,
                    this);

                ShowEmptyState();
            }
        }

        private void ShowEmptyState()
        {
            FileListEmptyState.Visibility = Visibility.Visible;
            FolderTreeEmptyState.Visibility = Visibility.Visible;
            FolderTree.Visibility = Visibility.Collapsed;
            FileList.Visibility = Visibility.Collapsed;
            SearchBox.IsEnabled = false;
        }

        private void BuildFolderTree()
        {
            _rootFolder = new FolderNodeViewModel
            {
                Name = System.IO.Path.GetFileName(_archivePath),
                FullPath = ""
            };

            var folderMap = new Dictionary<string, FolderNodeViewModel>
            {
                [""] = _rootFolder
            };

            foreach (var entry in _allEntries)
            {
                string parentPath = System.IO.Path.GetDirectoryName(entry.Path) ?? "";
                
                // Ensure parent folders exist
                EnsureFolderPath(folderMap, parentPath);

                // Add file to parent folder
                if (folderMap.TryGetValue(parentPath, out var parentFolder))
                {
                    parentFolder.Files.Add(new FileEntryViewModel
                    {
                        Path = entry.Path,
                        Name = entry.Name,
                        Size = entry.Size,
                        Modified = entry.ModifiedTime,
                        IsDirectory = entry.Type == 1,
                        IsEncrypted = entry.IsEncrypted
                    });
                    parentFolder.FileCount++;
                    parentFolder.TotalSize += entry.Size;
                }
            }

            // Update counts recursively
            UpdateFolderCounts(_rootFolder);

            // Set tree source
            FolderTree.ItemsSource = new[] { _rootFolder };
        }

        private void EnsureFolderPath(Dictionary<string, FolderNodeViewModel> folderMap, string path)
        {
            if (string.IsNullOrEmpty(path) || folderMap.ContainsKey(path))
                return;

            string parentPath = System.IO.Path.GetDirectoryName(path) ?? "";
            string folderName = System.IO.Path.GetFileName(path);

            // Ensure parent exists first
            EnsureFolderPath(folderMap, parentPath);

            // Create this folder
            var folder = new FolderNodeViewModel
            {
                Name = folderName,
                FullPath = path
            };

            folderMap[path] = folder;

            // Add to parent
            if (folderMap.TryGetValue(parentPath, out var parent))
            {
                parent.Subfolders.Add(folder);
            }
        }

        private void UpdateFolderCounts(FolderNodeViewModel folder)
        {
            foreach (var subfolder in folder.Subfolders)
            {
                UpdateFolderCounts(subfolder);
                folder.FileCount += subfolder.FileCount;
                folder.TotalSize += subfolder.TotalSize;
            }
        }

        private void ShowFolderContents(FolderNodeViewModel folder)
        {
            var items = new List<FileEntryViewModel>();

            // Add subfolders first
            foreach (var subfolder in folder.Subfolders)
            {
                items.Add(new FileEntryViewModel
                {
                    Name = subfolder.Name,
                    Path = subfolder.FullPath,
                    IsDirectory = true,
                    Size = subfolder.TotalSize,
                    Modified = DateTimeOffset.MinValue
                });
            }

            // Add files
            items.AddRange(folder.Files.OrderBy(f => f.Name));

            FileList.ItemsSource = items;
        }

        private void FolderTree_SelectedItemChanged(object sender, RoutedPropertyChangedEventArgs<object> e)
        {
            if (e.NewValue is FolderNodeViewModel folder)
            {
                ShowFolderContents(folder);
            }
        }

        private void SearchBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            string searchText = SearchBox.Text.Trim().ToLowerInvariant();

            if (string.IsNullOrEmpty(searchText))
            {
                ShowFolderContents(_rootFolder);
                return;
            }

            // Search all entries
            var matches = _allEntries
                .Where(entry => entry.Name.ToLowerInvariant().Contains(searchText) ||
                               entry.Path.ToLowerInvariant().Contains(searchText))
                .Select(e => new FileEntryViewModel
                {
                    Path = e.Path,
                    Name = e.Name,
                    Size = e.Size,
                    Modified = e.ModifiedTime,
                    IsDirectory = e.Type == 1,
                    IsEncrypted = e.IsEncrypted
                })
                .OrderBy(f => f.Name)
                .Take(500)
                .ToList();

            FileList.ItemsSource = matches;
        }

        private async void VerifyButton_Click(object sender, RoutedEventArgs e)
        {
            VerifyButton.IsEnabled = false;
            VerifyButton.Content = _loc["Shared.Dialog_ArchivePreview_Verifying"];

            try
            {
                var result = await _archiveService.VerifyArchiveAsync(_archivePath, VerificationLevel.Full);

                string message = result.Success
                    ? string.Format(_loc["Shared.Dialog_ArchivePreview_VerifySuccess"],
                        result.VerifiedOK, result.VerificationTimeMs)
                    : string.Format(_loc["Shared.Dialog_ArchivePreview_VerifyFailed"],
                        result.Missing, result.Corrupted, result.ErrorMessage);

                ModernMessageBox.Show(
                    message,
                    _loc["Shared.Dialog_ArchivePreview_VerifyResult"],
                    result.Success ? ModernMessageBoxType.Success : ModernMessageBoxType.Error,
                    ModernMessageBoxButtons.OK,
                    this);
            }
            catch (Exception ex)
            {
                ModernMessageBox.Show(
                    string.Format(_loc["Shared.Dialog_ArchivePreview_VerifyError"], ex.Message),
                    _loc["Shared.Common_Error"],
                    ModernMessageBoxType.Error,
                    ModernMessageBoxButtons.OK,
                    this);
            }
            finally
            {
                VerifyButton.IsEnabled = true;
                VerifyButton.Content = _loc["Shared.Dialog_ArchivePreview_VerifyButton"];
            }
        }

        private void CloseButton_Click(object sender, RoutedEventArgs e)
        {
            Close();
        }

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

        /// <summary>
        /// Show archive preview dialog
        /// </summary>
        public static async Task ShowPreviewAsync(Window owner, string archivePath)
        {
            var dialog = new ArchivePreviewDialog
            {
                Owner = owner
            };

            // Show the dialog immediately so the user sees it loading
            dialog.Show();

            // Load archive data in background
            await dialog.LoadArchiveAsync(archivePath);
        }
    }
}
