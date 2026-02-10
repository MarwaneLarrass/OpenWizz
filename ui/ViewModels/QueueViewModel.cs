// ============================================================================
// QueueViewModel.cs - ViewModel for queue panel operations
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

using System;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.ViewModels;

/// <summary>
/// ViewModel for the operation queue panel.
/// Wraps <see cref="QueueManager"/> and exposes bindable
/// properties, commands, and progress information.
/// </summary>
public partial class QueueViewModel : ObservableObject
{
    private readonly QueueManager _queueManager;
    private CancellationTokenSource? _cts;

    public QueueViewModel(QueueManager queueManager)
    {
        _queueManager = queueManager;

        // Mirror the service collection for binding
        Items = _queueManager.Queue;
    }

    // -----------------------------------------------------------------
    // Bindable state
    // -----------------------------------------------------------------

    /// <summary>Queue items bound to the ListView.</summary>
    public ObservableCollection<QueuedOperation> Items { get; }

    [ObservableProperty]
    private bool _isProcessing;

    [ObservableProperty]
    private int _overallProgress;

    [ObservableProperty]
    private string _statusText = string.Empty;

    [ObservableProperty]
    private string _errorMessage = string.Empty;

    /// <summary>Number of pending items.</summary>
    public int PendingCount => Items.Count(i => i.Status == OperationStatus.Pending);

    /// <summary>Number of completed items.</summary>
    public int CompletedCount => Items.Count(i => i.Status == OperationStatus.Completed);

    /// <summary>Number of failed items.</summary>
    public int FailedCount => Items.Count(i => i.Status == OperationStatus.Failed);

    // -----------------------------------------------------------------
    // Commands
    // -----------------------------------------------------------------

    /// <summary>Start processing the entire queue.</summary>
    [RelayCommand]
    private async Task StartQueueAsync()
    {
        if (IsProcessing)
        {
            return;
        }

        IsProcessing = true;
        ErrorMessage = string.Empty;
        _cts = new CancellationTokenSource();

        try
        {
            StatusText = "Processing queue…";
            await _queueManager.StartQueueAsync();
            StatusText = "Queue finished.";
        }
        catch (OperationCanceledException)
        {
            StatusText = "Queue cancelled.";
        }
        catch (Exception ex)
        {
            ErrorMessage = ex.Message;
            StatusText = "Queue failed.";
        }
        finally
        {
            IsProcessing = false;
            _cts?.Dispose();
            _cts = null;
            RefreshStats();
        }
    }

    /// <summary>Cancel the running queue.</summary>
    [RelayCommand]
    private void CancelQueue()
    {
        _cts?.Cancel();
        StatusText = "Cancelling…";
    }

    /// <summary>Remove a single item from the queue.</summary>
    [RelayCommand]
    private void RemoveItem(QueuedOperation? item)
    {
        if (item is null)
        {
            return;
        }
        Items.Remove(item);
        RefreshStats();
    }

    /// <summary>Clear all completed / failed items.</summary>
    [RelayCommand]
    private void ClearFinished()
    {
        var finished = Items
            .Where(i => i.Status is OperationStatus.Completed
                     or OperationStatus.Failed
                     or OperationStatus.Cancelled)
            .ToList();

        foreach (var item in finished)
        {
            Items.Remove(item);
        }

        RefreshStats();
    }

    // -----------------------------------------------------------------
    // Helpers
    // -----------------------------------------------------------------

    private void RefreshStats()
    {
        OnPropertyChanged(nameof(PendingCount));
        OnPropertyChanged(nameof(CompletedCount));
        OnPropertyChanged(nameof(FailedCount));
    }
}
