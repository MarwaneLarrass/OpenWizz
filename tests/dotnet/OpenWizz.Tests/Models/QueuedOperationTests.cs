using FluentAssertions;
using OpenWizz.UI.Models;

namespace OpenWizz.Tests.Models;

/// <summary>
/// Tests for <see cref="QueuedOperation"/>, <see cref="ExportOperation"/>,
/// and <see cref="ImportOperation"/> model properties that contain business logic.
/// </summary>
public class QueuedOperationTests
{
    #region Progress clamping

    [Fact]
    public void WhenProgressIsSetBelowZeroThenItIsClampedToZero()
    {
        var op = new ExportOperation { Username = "user" };

        op.Progress = -50;

        op.Progress.Should().Be(0);
    }

    [Fact]
    public void WhenProgressIsSetAbove100ThenItIsClampedTo100()
    {
        var op = new ExportOperation { Username = "user" };

        op.Progress = 200;

        op.Progress.Should().Be(100);
    }

    [Fact]
    public void WhenProgressIsSetToValidValueThenItIsStoredAsIs()
    {
        var op = new ExportOperation { Username = "user" };

        op.Progress = 42;

        op.Progress.Should().Be(42);
    }

    #endregion

    #region Status helpers

    [Fact]
    public void WhenStatusIsPendingThenCanCancelIsTrue()
    {
        var op = new ExportOperation { Status = OperationStatus.Pending };

        op.CanCancel.Should().BeTrue();
    }

    [Fact]
    public void WhenStatusIsInProgressThenCanCancelIsTrue()
    {
        var op = new ExportOperation { Status = OperationStatus.InProgress };

        op.CanCancel.Should().BeTrue();
    }

    [Fact]
    public void WhenStatusIsCompletedThenCanCancelIsFalse()
    {
        var op = new ExportOperation { Status = OperationStatus.Completed };

        op.CanCancel.Should().BeFalse();
    }

    [Fact]
    public void WhenStatusIsFailedThenIsFailed()
    {
        var op = new ExportOperation { Status = OperationStatus.Failed };

        op.IsFailed.Should().BeTrue();
        op.IsCompleted.Should().BeFalse();
    }

    [Fact]
    public void WhenStatusIsCompletedThenIsCompleted()
    {
        var op = new ExportOperation { Status = OperationStatus.Completed };

        op.IsCompleted.Should().BeTrue();
        op.IsFailed.Should().BeFalse();
    }

    [Fact]
    public void WhenStatusIsPendingThenCanMoveIsTrue()
    {
        var op = new ExportOperation { Status = OperationStatus.Pending };

        op.CanMove.Should().BeTrue();
    }

    [Fact]
    public void WhenStatusIsNotPendingThenCanMoveIsFalse()
    {
        var op = new ExportOperation { Status = OperationStatus.InProgress };

        op.CanMove.Should().BeFalse();
    }

    #endregion

    #region Duration

    [Fact]
    public void WhenStartedAtIsNullThenDurationIsNull()
    {
        var op = new ExportOperation { Username = "user" };

        op.Duration.Should().BeNull();
        op.DurationText.Should().Be("-");
    }

    [Fact]
    public void WhenStartedAtIsSetAndCompletedAtIsSetThenDurationIsTheDifference()
    {
        var op = new ExportOperation { Username = "user" };
        var start = new DateTime(2026, 1, 1, 12, 0, 0);
        var end = new DateTime(2026, 1, 1, 12, 0, 45);

        op.StartedAt = start;
        op.CompletedAt = end;

        op.Duration.Should().Be(TimeSpan.FromSeconds(45));
    }

    [Fact]
    public void WhenDurationIsUnderOneMinuteThenDurationTextShowsSeconds()
    {
        var op = new ExportOperation { Username = "user" };
        op.StartedAt = new DateTime(2026, 1, 1, 12, 0, 0);
        op.CompletedAt = new DateTime(2026, 1, 1, 12, 0, 30);

        op.DurationText.Should().EndWith("s");
    }

    [Fact]
    public void WhenDurationIsOverOneMinuteThenDurationTextShowsMinutes()
    {
        var op = new ExportOperation { Username = "user" };
        op.StartedAt = new DateTime(2026, 1, 1, 12, 0, 0);
        op.CompletedAt = new DateTime(2026, 1, 1, 12, 5, 0);

        op.DurationText.Should().EndWith("m");
    }

    [Fact]
    public void WhenDurationIsOverOneHourThenDurationTextShowsHours()
    {
        var op = new ExportOperation { Username = "user" };
        op.StartedAt = new DateTime(2026, 1, 1, 12, 0, 0);
        op.CompletedAt = new DateTime(2026, 1, 1, 14, 0, 0);

        op.DurationText.Should().EndWith("h");
    }

    #endregion

    #region ExportOperation specifics

    [Fact]
    public void WhenExportOperationIsCreatedThenTypeIsExport()
    {
        var op = new ExportOperation();

        op.Type.Should().Be(OperationType.Export);
    }

    [Fact]
    public void WhenDestinationPathIsNullThenHasDestinationIsFalse()
    {
        var op = new ExportOperation { Username = "user", DestinationPath = null };

        op.HasDestination.Should().BeFalse();
    }

    [Fact]
    public void WhenDestinationPathIsSetThenHasDestinationIsTrue()
    {
        var op = new ExportOperation { Username = "user", DestinationPath = @"C:\Exports" };

        op.HasDestination.Should().BeTrue();
    }

    [Fact]
    public void WhenProfileSizeIsZeroThenArchiveSizeTextIsUnknown()
    {
        var op = new ExportOperation { ProfileSize = 0 };

        op.ArchiveSizeText.Should().Be("Unknown");
    }

    [Fact]
    public void WhenProfileSizeIsInMegabyteRangeThenArchiveSizeTextEndsMB()
    {
        var op = new ExportOperation { ProfileSize = 512 * 1024 * 1024 }; // 512 MB

        op.ArchiveSizeText.Should().EndWith("MB");
    }

    [Fact]
    public void WhenProfileSizeIsOverGigabyteThenArchiveSizeTextEndsGB()
    {
        var op = new ExportOperation { ProfileSize = 2L * 1024 * 1024 * 1024 }; // 2 GB

        op.ArchiveSizeText.Should().EndWith("GB");
    }

    [Fact]
    public void WhenFullCopyIsDefaultThenItIsFalse()
    {
        var op = new ExportOperation();

        op.FullCopy.Should().BeFalse();
    }

    [Fact]
    public void WhenFullCopyIsSetThenItIsTrue()
    {
        var op = new ExportOperation { FullCopy = true };

        op.FullCopy.Should().BeTrue();
    }

    #endregion

    #region ImportOperation specifics

    [Fact]
    public void WhenImportOperationIsCreatedThenTypeIsImport()
    {
        var op = new ImportOperation();

        op.Type.Should().Be(OperationType.Import);
    }

    [Fact]
    public void WhenArchiveSizeIsZeroThenArchiveSizeTextIsUnknown()
    {
        var op = new ImportOperation { ArchiveSize = 0 };

        op.ArchiveSizeText.Should().Be("Unknown");
    }

    [Fact]
    public void WhenRestoreItemsAreDefaultThenRestoreItemCountIsGreaterThanZero()
    {
        var op = new ImportOperation();

        // Default: Documents, Desktop, Downloads, Pictures, Videos, Music, AppData, WiFi = 8
        op.RestoreItemCount.Should().BeGreaterThan(0);
    }

    [Fact]
    public void WhenAllRestoreOptionsAreDisabledThenRestoreItemCountIsZero()
    {
        var op = new ImportOperation
        {
            RestoreDocuments = false,
            RestoreDesktop = false,
            RestoreDownloads = false,
            RestorePictures = false,
            RestoreVideos = false,
            RestoreMusic = false,
            RestoreAppData = false,
            RestoreRegistry = false,
            RestoreWiFiProfiles = false
        };

        op.RestoreItemCount.Should().Be(0);
    }

    [Fact]
    public void WhenFullImportIsEnabledThenDetailedDescriptionContainsFull()
    {
        var op = new ImportOperation { FullImport = true };

        op.DetailedDescription.Should().Contain("Full");
    }

    [Fact]
    public void WhenOverwriteExistingIsEnabledThenDetailedDescriptionContainsOverwrite()
    {
        var op = new ImportOperation { OverwriteExisting = true };

        op.DetailedDescription.Should().Contain("Overwrite");
    }

    [Fact]
    public void WhenNoRestoreOptionsAreSetThenDetailedDescriptionIndicatesNothingToRestore()
    {
        var op = new ImportOperation
        {
            RestoreDocuments = false,
            RestoreDesktop = false,
            RestoreDownloads = false,
            RestorePictures = false,
            RestoreVideos = false,
            RestoreMusic = false,
            RestoreAppData = false,
            RestoreRegistry = false,
            RestoreWiFiProfiles = false
        };

        op.DetailedDescription.Should().Be("Nothing to restore");
    }

    #endregion

    #region PropertyChanged notification

    [Fact]
    public void WhenProgressChangesPropertyChangedIsRaised()
    {
        var op = new ExportOperation { Username = "user" };
        var raised = new List<string?>();
        op.PropertyChanged += (_, e) => raised.Add(e.PropertyName);

        op.Progress = 50;

        raised.Should().Contain(nameof(QueuedOperation.Progress));
    }

    [Fact]
    public void WhenProgressDoesNotChangeThenPropertyChangedIsNotRaised()
    {
        var op = new ExportOperation { Username = "user" };
        op.Progress = 30;
        var raised = new List<string?>();
        op.PropertyChanged += (_, e) => raised.Add(e.PropertyName);

        op.Progress = 30; // same value

        raised.Should().NotContain(nameof(QueuedOperation.Progress));
    }

    [Fact]
    public void WhenOperationHasUniqueIdThenTwoOperationsHaveDifferentIds()
    {
        var op1 = new ExportOperation();
        var op2 = new ExportOperation();

        op1.Id.Should().NotBe(op2.Id);
    }

    #endregion
}
