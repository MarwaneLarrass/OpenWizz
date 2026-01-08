# ?? IMPLEMENTATION PLAN: Queue Progress & Profile Merge Detection

## Overview
Implement detailed progress tracking for export/import operations and add profile merge detection like Transwiz.

---

## ? Phase 1: C++ DLL Progress Tracking

### 1.1 Created Files
- ? **`../main/header/ProgressTracking.hpp`** - Progress structures

### 1.2 Structures Added
```cpp
struct OperationProgress {
    int percentComplete;
    std::wstring currentOperation;
    std::wstring currentFile;
    uint64_t bytesProcessed;
    uint64_t totalBytes;
    uint64_t filesProcessed;
    uint64_t totalFiles;
    double speedMBps;
    int estimatedSecondsRemaining;
    std::wstring currentStage;
    int currentStageNumber;
    int totalStages;
};

struct ProfileConflictInfo {
    bool profileExists;
    std::wstring existingProfilePath;
    uint64_t existingProfileSize;
    int64_t existingProfileLastModified;
    bool isProfileLoaded;
    std::wstring username;
};

enum class ProfileMergeMode {
    Overwrite, Merge, Skip, Prompt, Cancel
};
```

---

## ?? Phase 2: Required C++ Changes (TODO)

### 2.1 Update `CoreApiExports.cpp`
```cpp
// Add detailed progress structure for P/Invoke
struct ExportedProgressInfo {
    int32_t percentComplete;
    wchar_t currentOperation[512];
    wchar_t currentFile[260];
    uint64_t bytesProcessed;
    uint64_t totalBytes;
    uint64_t filesProcessed;
    uint64_t totalFiles;
    double speedMBps;
    int32_t estimatedSecondsRemaining;
    wchar_t currentStage[128];
    int32_t currentStageNumber;
    int32_t totalStages;
};

// Add profile conflict structure
struct ExportedProfileConflict {
    int32_t profileExists;
    wchar_t existingProfilePath[260];
    uint64_t existingProfileSize;
    int64_t existingProfileLastModified;
    int32_t isProfileLoaded;
    wchar_t username[256];
};

// Add callback type
typedef int32_t(__stdcall *DetailedProgressCallback)(const ExportedProgressInfo* info);

// Add profile existence check
__declspec(dllexport) int32_t __stdcall CoreApi_CheckProfileExists(
    void* handle,
    const wchar_t* username,
    ExportedProfileConflict* conflictInfo);

// Update export/import with detailed progress
__declspec(dllexport) int32_t __stdcall CoreApi_ExportProfileWithDetailedProgress(
    void* handle,
    const wchar_t* username,
    const wchar_t* destinationPath,
    DetailedProgressCallback progressCallback,
    ExportedResult* result);

__declspec(dllexport) int32_t __stdcall CoreApi_ImportProfileWithDetailedProgress(
    void* handle,
    const wchar_t* archivePath,
    const wchar_t* destinationUser,
    int32_t mergeMode,  // ProfileMergeMode
    DetailedProgressCallback progressCallback,
    ExportedResult* result);
```

### 2.2 Update `ProfileManager.cpp`
```cpp
// Add progress reporting during file operations
void ProfileManager::CopyFileWithProgress(
    const std::wstring& source,
    const std::wstring& dest,
    ProgressTracker& tracker)
{
    // Open source file
    // Get file size
    // Copy in chunks (1MB)
    // Report progress after each chunk:
    tracker.ReportFileProgress(currentFile, bytesRead, fileSize);
}

// Add profile existence check
ProfileConflictInfo ProfileManager::CheckProfileConflict(
    const std::wstring& username)
{
    ProfileConflictInfo info;
    
    // Check if profile path exists
    // Get profile size
    // Get last modified time
    // Check if profile is loaded (registry)
    
    return info;
}

// Update ExportProfile to report detailed progress
OwResult ProfileManager::ExportProfile(...)
{
    ProgressTracker tracker;
    tracker.SetTotalStages(5);
    
    // Stage 1: Analyzing
    tracker.SetCurrentStage(1, L"Analyzing profile...");
    auto files = ScanProfileFiles(profilePath, options);
    tracker.SetTotalFiles(files.size());
    tracker.SetTotalBytes(CalculateTotalSize(files));
    
    // Stage 2: Creating VSS snapshot
    tracker.SetCurrentStage(2, L"Creating shadow copy...");
    // ...
    
    // Stage 3: Copying files
    tracker.SetCurrentStage(3, L"Copying files...");
    for (const auto& file : files) {
        tracker.SetCurrentFile(file.path);
        CopyFileWithProgress(file.source, file.dest, tracker);
        tracker.FileCompleted();
    }
    
    // Stage 4: Exporting registry
    tracker.SetCurrentStage(4, L"Exporting registry...");
    // ...
    
    // Stage 5: Compressing
    tracker.SetCurrentStage(5, L"Creating archive...");
    // ...
    
    tracker.Complete();
}
```

---

## ?? Phase 3: Required C# Changes (TODO)

### 3.1 Update `CoreApiInteropOptimized.cs`
```csharp
// Add detailed progress structure
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
public struct NativeProgressInfo
{
    public int PercentComplete;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string CurrentOperation;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
    public string CurrentFile;
    public ulong BytesProcessed;
    public ulong TotalBytes;
    public ulong FilesProcessed;
    public ulong TotalFiles;
    public double SpeedMBps;
    public int EstimatedSecondsRemaining;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string CurrentStage;
    public int CurrentStageNumber;
    public int TotalStages;
}

// Add profile conflict structure
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
public struct NativeProfileConflict
{
    public int ProfileExists;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
    public string ExistingProfilePath;
    public ulong ExistingProfileSize;
    public long ExistingProfileLastModified;
    public int IsProfileLoaded;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
    public string Username;
}

// Add delegate for detailed progress
[UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet = CharSet.Unicode)]
public delegate int DetailedProgressCallback(ref NativeProgressInfo info);

// Add P/Invoke declarations
internal static class CoreApiNative
{
    [DllImport(DllName)]
    public static extern int CoreApi_CheckProfileExists(
        IntPtr handle,
        [MarshalAs(UnmanagedType.LPWStr)] string username,
        out NativeProfileConflict conflictInfo);

    [DllImport(DllName)]
    public static extern int CoreApi_ExportProfileWithDetailedProgress(
        IntPtr handle,
        [MarshalAs(UnmanagedType.LPWStr)] string username,
        [MarshalAs(UnmanagedType.LPWStr)] string destinationPath,
        DetailedProgressCallback progressCallback,
        out NativeResult result);

    [DllImport(DllName)]
    public static extern int CoreApi_ImportProfileWithDetailedProgress(
        IntPtr handle,
        [MarshalAs(UnmanagedType.LPWStr)] string archivePath,
        [MarshalAs(UnmanagedType.LPWStr)] string destinationUser,
        int mergeMode,
        DetailedProgressCallback progressCallback,
        out NativeResult result);
}

// Add to ManagedCoreApi class
public NativeProfileConflict CheckProfileExists(string username)
{
    ThrowIfDisposed();
    CoreApiNative.CoreApi_CheckProfileExists(_handle, username, out var conflict);
    return conflict;
}

public NativeResult ExportProfileWithDetailedProgress(
    string username,
    string destinationPath,
    Action<NativeProgressInfo>? progressCallback)
{
    ThrowIfDisposed();
    
    NativeResult result = default;
    
    if (progressCallback != null)
    {
        CoreApiNative.DetailedProgressCallback nativeCallback = (ref NativeProgressInfo info) =>
        {
            progressCallback(info);
            return 1; // Continue
        };
        
        CoreApiNative.CoreApi_ExportProfileWithDetailedProgress(
            _handle, username, destinationPath, nativeCallback, out result);
    }
    else
    {
        CoreApiNative.CoreApi_ExportProfile(_handle, username, destinationPath, out result);
    }
    
    return result;
}
```

### 3.2 Update `Models/QueuedOperation.cs`
```csharp
public abstract class QueuedOperation : INotifyPropertyChanged
{
    // ADD new properties
    private string _currentFile = string.Empty;
    private ulong _bytesProcessed;
    private ulong _totalBytes;
    private ulong _filesProcessed;
    private ulong _totalFiles;
    private double _speedMBps;
    private int _estimatedSecondsRemaining = -1;
    private string _currentStage = string.Empty;
    private int _currentStageNumber;
    private int _totalStages;
    
    public string CurrentFile
    {
        get => _currentFile;
        set { _currentFile = value; OnPropertyChanged(); }
    }
    
    public ulong BytesProcessed
    {
        get => _bytesProcessed;
        set { _bytesProcessed = value; OnPropertyChanged(); OnPropertyChanged(nameof(BytesProcessedText)); }
    }
    
    public ulong TotalBytes
    {
        get => _totalBytes;
        set { _totalBytes = value; OnPropertyChanged(); OnPropertyChanged(nameof(TotalBytesText)); }
    }
    
    public string BytesProcessedText =>
        FormatBytes(BytesProcessed) + " / " + FormatBytes(TotalBytes);
    
    public ulong FilesProcessed
    {
        get => _filesProcessed;
        set { _filesProcessed = value; OnPropertyChanged(); OnPropertyChanged(nameof(FilesProgressText)); }
    }
    
    public ulong TotalFiles
    {
        get => _totalFiles;
        set { _totalFiles = value; OnPropertyChanged(); OnPropertyChanged(nameof(FilesProgressText)); }
    }
    
    public string FilesProgressText =>
        $"{FilesProcessed} / {TotalFiles} files";
    
    public double SpeedMBps
    {
        get => _speedMBps;
        set { _speedMBps = value; OnPropertyChanged(); OnPropertyChanged(nameof(SpeedText)); }
    }
    
    public string SpeedText =>
        SpeedMBps > 0 ? $"{SpeedMBps:F1} MB/s" : "";
    
    public int EstimatedSecondsRemaining
    {
        get => _estimatedSecondsRemaining;
        set { _estimatedSecondsRemaining = value; OnPropertyChanged(); OnPropertyChanged(nameof(EstimatedTimeText)); }
    }
    
    public string EstimatedTimeText
    {
        get
        {
            if (EstimatedSecondsRemaining < 0) return "";
            if (EstimatedSecondsRemaining < 60) return $"{EstimatedSecondsRemaining}s remaining";
            int minutes = EstimatedSecondsRemaining / 60;
            if (minutes < 60) return $"{minutes}m remaining";
            int hours = minutes / 60;
            return $"{hours}h {minutes % 60}m remaining";
        }
    }
    
    public string CurrentStage
    {
        get => _currentStage;
        set { _currentStage = value; OnPropertyChanged(); }
    }
    
    public int CurrentStageNumber
    {
        get => _currentStageNumber;
        set { _currentStageNumber = value; OnPropertyChanged(); OnPropertyChanged(nameof(StageText)); }
    }
    
    public int TotalStages
    {
        get => _totalStages;
        set { _totalStages = value; OnPropertyChanged(); OnPropertyChanged(nameof(StageText)); }
    }
    
    public string StageText =>
        TotalStages > 0 ? $"Stage {CurrentStageNumber}/{TotalStages}: {CurrentStage}" : CurrentStage;
    
    private static string FormatBytes(ulong bytes)
    {
        if (bytes < 1024) return $"{bytes} B";
        if (bytes < 1024 * 1024) return $"{bytes / 1024.0:F1} KB";
        if (bytes < 1024 * 1024 * 1024) return $"{bytes / (1024.0 * 1024):F1} MB";
        return $"{bytes / (1024.0 * 1024 * 1024):F1} GB";
    }
}
```

### 3.3 Update `Services/QueueManager.cs`
```csharp
private async Task ProcessOperationAsync(QueuedOperation operation, CancellationToken cancellationToken, IProgress<int>? externalProgress = null)
{
    operation.Status = OperationStatus.InProgress;
    operation.StartedAt = DateTime.Now;
    operation.Progress = 0;

    try
    {
        NativeResult result;

        if (operation is ExportOperation exportOp)
        {
            // Use detailed progress callback
            result = await Task.Run(() => _coreApi.ExportProfileWithDetailedProgress(
                exportOp.Username,
                exportOp.DestinationPath!,
                (progressInfo) =>
                {
                    // Update operation with detailed progress
                    operation.Progress = progressInfo.PercentComplete;
                    operation.CurrentFile = Path.GetFileName(progressInfo.CurrentFile);
                    operation.BytesProcessed = progressInfo.BytesProcessed;
                    operation.TotalBytes = progressInfo.TotalBytes;
                    operation.FilesProcessed = progressInfo.FilesProcessed;
                    operation.TotalFiles = progressInfo.TotalFiles;
                    operation.SpeedMBps = progressInfo.SpeedMBps;
                    operation.EstimatedSecondsRemaining = progressInfo.EstimatedSecondsRemaining;
                    operation.CurrentStage = progressInfo.CurrentStage;
                    operation.CurrentStageNumber = progressInfo.CurrentStageNumber;
                    operation.TotalStages = progressInfo.TotalStages;
                    
                    externalProgress?.Report(progressInfo.PercentComplete);
                }),
                cancellationToken);
        }
        else if (operation is ImportOperation importOp)
        {
            // Check if profile exists first
            var conflict = _coreApi.CheckProfileExists(importOp.TargetUsername);
            
            if (conflict.ProfileExists != 0)
            {
                // Show merge dialog on UI thread
                var mergeMode = await ShowMergeDialogAsync(conflict);
                
                if (mergeMode == ProfileMergeMode.Cancel)
                {
                    operation.Status = OperationStatus.Cancelled;
                    operation.ErrorMessage = "User cancelled due to profile conflict";
                    return;
                }
                
                // Import with merge mode
                result = await Task.Run(() => _coreApi.ImportProfileWithDetailedProgress(
                    importOp.ArchivePath,
                    importOp.TargetUsername,
                    (int)mergeMode,
                    (progressInfo) =>
                    {
                        // Update progress...
                    }),
                    cancellationToken);
            }
            else
            {
                // Normal import
                result = await Task.Run(() => _coreApi.ImportProfileWithDetailedProgress(
                    importOp.ArchivePath,
                    importOp.TargetUsername,
                    0, // Overwrite mode
                    (progressInfo) =>
                    {
                        // Update progress...
                    }),
                    cancellationToken);
            }
        }

        // Rest of completion logic...
    }
    catch (Exception ex)
    {
        // Error handling...
    }
}

private async Task<ProfileMergeMode> ShowMergeDialogAsync(NativeProfileConflict conflict)
{
    ProfileMergeMode result = ProfileMergeMode.Cancel;
    
    await Application.Current.Dispatcher.InvokeAsync(() =>
    {
        var dialog = new ProfileMergeDialog(conflict);
        if (dialog.ShowDialog() == true)
        {
            result = dialog.SelectedMode;
        }
    });
    
    return result;
}
```

### 3.4 Create `Views/ProfileMergeDialog.xaml`
```xaml
<Window x:Class="OpenWizz.UI.Views.ProfileMergeDialog"
        xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
        Title="Profile Already Exists" Width="500" Height="350"
        WindowStartupLocation="CenterOwner" ResizeMode="NoResize">
    <Grid Margin="20">
        <Grid.RowDefinitions>
            <RowDefinition Height="Auto"/>
            <RowDefinition Height="Auto"/>
            <RowDefinition Height="*"/>
            <RowDefinition Height="Auto"/>
        </Grid.RowDefinitions>
        
        <!-- Warning Icon & Title -->
        <StackPanel Grid.Row="0" Orientation="Horizontal" Margin="0,0,0,20">
            <TextBlock Text="??" FontSize="32" Margin="0,0,15,0"/>
            <StackPanel>
                <TextBlock Text="Profile Already Exists" FontSize="18" FontWeight="Bold"/>
                <TextBlock Text="{Binding Username, StringFormat='The profile ''{0}'' already exists on this system.'}"
                           Foreground="Gray" Margin="0,5,0,0"/>
            </StackPanel>
        </StackPanel>
        
        <!-- Profile Details -->
        <Border Grid.Row="1" Background="#F5F5F5" Padding="15" CornerRadius="5" Margin="0,0,0,20">
            <StackPanel>
                <TextBlock Text="Existing Profile Information:" FontWeight="Bold" Margin="0,0,0,10"/>
                <TextBlock Text="{Binding ProfilePath, StringFormat='Path: {0}'}" Margin="0,0,0,5"/>
                <TextBlock Text="{Binding ProfileSize, StringFormat='Size: {0}'}" Margin="0,0,0,5"/>
                <TextBlock Text="{Binding LastModified, StringFormat='Last Modified: {0}'}" Margin="0,0,0,5"/>
                <TextBlock Text="{Binding IsLoaded, StringFormat='Status: {0}'}" Margin="0,0,0,5"
                           Foreground="{Binding IsLoadedColor}"/>
            </StackPanel>
        </Border>
        
        <!-- Merge Options -->
        <StackPanel Grid.Row="2">
            <TextBlock Text="How would you like to proceed?" FontWeight="Bold" Margin="0,0,0,10"/>
            
            <RadioButton x:Name="OverwriteRadio" GroupName="MergeMode" IsChecked="True" Margin="0,5">
                <StackPanel>
                    <TextBlock Text="Overwrite (Replace All)" FontWeight="Bold"/>
                    <TextBlock Text="Replace the entire existing profile with imported data"
                               Foreground="Gray" Margin="20,2,0,0"/>
                </StackPanel>
            </RadioButton>
            
            <RadioButton x:Name="MergeRadio" GroupName="MergeMode" Margin="0,5">
                <StackPanel>
                    <TextBlock Text="Merge (Keep Newer)" FontWeight="Bold"/>
                    <TextBlock Text="Keep newer files from both profiles"
                               Foreground="Gray" Margin="20,2,0,0"/>
                </StackPanel>
            </RadioButton>
            
            <RadioButton x:Name="SkipRadio" GroupName="MergeMode" Margin="0,5">
                <StackPanel>
                    <TextBlock Text="Skip (Keep Existing)" FontWeight="Bold"/>
                    <TextBlock Text="Only add new files, skip files that already exist"
                               Foreground="Gray" Margin="20,2,0,0"/>
                </StackPanel>
            </RadioButton>
        </StackPanel>
        
        <!-- Buttons -->
        <StackPanel Grid.Row="3" Orientation="Horizontal" HorizontalAlignment="Right" Margin="0,20,0,0">
            <Button Content="Cancel" Width="100" Height="35" Margin="0,0,10,0" Click="CancelButton_Click"/>
            <Button Content="Continue" Width="100" Height="35" Click="ContinueButton_Click"
                    Style="{StaticResource AccentButtonStyle}"/>
        </StackPanel>
    </Grid>
</Window>
```

---

## ?? Phase 4: Queue UI Enhancements (TODO)

### 4.1 Update Queue Item Template in XAML
```xaml
<!-- Add to Views/QueueView.xaml -->
<DataTemplate>
    <Border BorderBrush="#E0E0E0" BorderThickness="1" CornerRadius="8" Padding="15" Margin="0,5">
        <Grid>
            <Grid.RowDefinitions>
                <RowDefinition Height="Auto"/>
                <RowDefinition Height="Auto"/>
                <RowDefinition Height="Auto"/>
                <RowDefinition Height="Auto"/>
            </Grid.RowDefinitions>
            
            <!-- Row 0: Header -->
            <StackPanel Grid.Row="0" Orientation="Horizontal">
                <TextBlock Text="{Binding TypeIcon}" FontSize="20" Margin="0,0,10,0"/>
                <TextBlock Text="{Binding Description}" FontWeight="Bold" VerticalAlignment="Center"/>
                <TextBlock Text="{Binding StatusText}" Margin="10,0,0,0" Foreground="{Binding StatusColor}"/>
            </StackPanel>
            
            <!-- Row 1: Stage & Progress -->
            <StackPanel Grid.Row="1" Margin="0,10,0,0" Visibility="{Binding IsInProgress, Converter={StaticResource BoolToVisibilityConverter}}">
                <TextBlock Text="{Binding StageText}" FontSize="12" Foreground="Gray"/>
                <ProgressBar Value="{Binding Progress}" Height="6" Margin="0,5,0,0"/>
                <TextBlock Text="{Binding Progress, StringFormat='{}{0}%'}" FontSize="12" Foreground="Gray" HorizontalAlignment="Right"/>
            </StackPanel>
            
            <!-- Row 2: File Details -->
            <Grid Grid.Row="2" Margin="0,10,0,0" Visibility="{Binding IsInProgress, Converter={StaticResource BoolToVisibilityConverter}}">
                <Grid.ColumnDefinitions>
                    <ColumnDefinition Width="*"/>
                    <ColumnDefinition Width="Auto"/>
                </Grid.ColumnDefinitions>
                
                <StackPanel Grid.Column="0">
                    <TextBlock Text="{Binding CurrentFile}" FontSize="11" Foreground="#666" TextTrimming="CharacterEllipsis"/>
                    <TextBlock Text="{Binding FilesProgressText}" FontSize="11" Foreground="#666" Margin="0,2,0,0"/>
                </StackPanel>
                
                <StackPanel Grid.Column="1" HorizontalAlignment="Right">
                    <TextBlock Text="{Binding SpeedText}" FontSize="11" Foreground="#666" HorizontalAlignment="Right"/>
                    <TextBlock Text="{Binding EstimatedTimeText}" FontSize="11" Foreground="#666" Margin="0,2,0,0" HorizontalAlignment="Right"/>
                </StackPanel>
            </Grid>
            
            <!-- Row 3: Bytes Progress -->
            <TextBlock Grid.Row="3" Text="{Binding BytesProcessedText}" FontSize="11" Foreground="#666" Margin="0,5,0,0"
                       Visibility="{Binding IsInProgress, Converter={StaticResource BoolToVisibilityConverter}}"/>
        </Grid>
    </Border>
</DataTemplate>
```

---

## ? Testing Checklist

### Export Progress
- [ ] Shows "Analyzing profile..." stage
- [ ] Shows "Creating shadow copy..." stage
- [ ] Shows "Copying files..." with current file name
- [ ] Shows file progress (X / Y files)
- [ ] Shows byte progress (X MB / Y MB)
- [ ] Shows transfer speed (MB/s)
- [ ] Shows estimated time remaining
- [ ] Progress bar updates smoothly
- [ ] Shows "Exporting registry..." stage
- [ ] Shows "Creating archive..." stage

### Import Progress
- [ ] Shows "Extracting archive..." stage
- [ ] Shows "Analyzing files..." stage
- [ ] Shows "Copying files..." with current file name
- [ ] Shows file and byte progress
- [ ] Shows transfer speed
- [ ] Shows estimated time remaining
- [ ] Shows "Restoring registry..." stage (if enabled)
- [ ] Progress completes at 100%

### Profile Merge Detection
- [ ] Detects existing profile before import
- [ ] Shows warning dialog with profile details
- [ ] Lists existing profile size and last modified
- [ ] Shows if profile is currently in use
- [ ] Offers Overwrite option
- [ ] Offers Merge (keep newer) option
- [ ] Offers Skip (keep existing) option
- [ ] Allows Cancel
- [ ] Selected option applies to import
- [ ] Import respects merge mode

### Queue Display
- [ ] Queue shows current file being processed
- [ ] Queue shows file count progress
- [ ] Queue shows bytes processed / total
- [ ] Queue shows transfer speed
- [ ] Queue shows time remaining
- [ ] Queue shows current stage
- [ ] UI updates in real-time without freezing
- [ ] Multiple operations in queue show individual progress

---

## ?? Summary

**Total Implementation Estimate:** 8-12 hours
- C++ progress tracking: 3-4 hours
- C# interop & models: 2-3 hours
- Profile merge detection: 2-3 hours
- UI updates: 2-3 hours
- Testing & debugging: 2-3 hours

**Key Benefits:**
- ? Real-time progress tracking like Transwiz
- ? File-level details visible in queue
- ? Transfer speed and ETA
- ? Profile merge detection
- ? User can choose overwrite/merge/skip
- ? Professional queue management

**Next Steps:**
1. Implement C++ progress callback in ProfileManager
2. Add profile existence check in C++
3. Update C# interop with detailed progress structures
4. Enhance QueuedOperation model with progress properties
5. Create ProfileMergeDialog
6. Update queue UI with progress details
7. Test complete flow

Would you like me to implement any specific phase first?
