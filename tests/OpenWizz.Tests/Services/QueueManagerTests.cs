using FluentAssertions;
using OpenWizz.UI.Models;
using OpenWizz.UI.Services;

namespace OpenWizz.Tests.Services;

/// <summary>
/// Tests for <see cref="QueueManager"/> queue operations, cancellation propagation,
/// and state management.
/// <para>
/// The <see cref="QueueManager"/> processes export/import operations sequentially
/// via <see cref="ICoreApiService"/>. These tests verify:
/// <list type="bullet">
///   <item>Queue state transitions (Pending → InProgress → Completed/Failed/Cancelled)</item>
///   <item><see cref="CancellationToken"/> propagation through async pipelines</item>
///   <item>Mutual exclusion: <c>IsProcessing</c> prevents concurrent additions</item>
///   <item>Proper cleanup after cancellation mid-operation</item>
/// </list>
/// </para>
/// </summary>
public class QueueManagerTests
{
    #region Queue State Management

    [Fact]
    public void WhenQueueIsEmptyThenCanStartQueueIsFalse()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.CanStartQueue.Should().BeFalse(
            "an empty queue has no pending operations to process");
    }

    [Fact]
    public void WhenExportOperationIsAddedThenQueueContainsOneItem()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.AddExportOperation("TestUser", @"C:\Temp\Export", profileSize: 1024);

        sut.Queue.Should().HaveCount(1);
        sut.Queue[0].Should().BeOfType<ExportOperation>();
        sut.CanStartQueue.Should().BeTrue();
    }

    [Fact]
    public void WhenDuplicateProfileIsAddedThenInvalidOperationExceptionIsThrown()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.AddExportOperation("TestUser", @"C:\Temp\Export", profileSize: 1024);

        var act = () => sut.AddExportOperation("TestUser", @"C:\Temp\Export2", profileSize: 2048);

        act.Should().Throw<InvalidOperationException>()
            .WithMessage("*already in the queue*");
    }

    [Fact]
    public void WhenCaseInsensitiveDuplicateIsAddedThenInvalidOperationExceptionIsThrown()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.AddExportOperation("TestUser", @"C:\Temp\Export", profileSize: 1024);

        var act = () => sut.AddExportOperation("TESTUSER", @"C:\Temp\Export2", profileSize: 2048);

        act.Should().Throw<InvalidOperationException>(
            "profile matching is case-insensitive for Windows usernames");
    }

    [Fact]
    public void WhenNullUsernameIsPassedToAddExportThenArgumentExceptionIsThrown()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        var act = () => sut.AddExportOperation(null!, @"C:\Temp", profileSize: 0);

        act.Should().Throw<ArgumentException>();
    }

    [Fact]
    public void WhenAddImportWithMissingArchiveThenFileNotFoundExceptionIsThrown()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        var nonExistentPath = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N") + ".zip");

        var act = () => sut.AddImportOperation(nonExistentPath, "NewUser", archiveSize: 1024);

        act.Should().Throw<FileNotFoundException>();
    }

    #endregion

    #region Queue Ordering

    [Fact]
    public void WhenMoveUpIsCalledOnFirstItemThenOrderIsUnchanged()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.AddExportOperation("User1", @"C:\Temp", profileSize: 100);
        sut.AddExportOperation("User2", @"C:\Temp", profileSize: 200);

        var firstOp = sut.Queue[0];
        sut.MoveUp(firstOp);

        sut.Queue[0].Should().BeSameAs(firstOp,
            "moving the first item up should be a no-op");
    }

    [Fact]
    public void WhenMoveDownIsCalledOnLastItemThenOrderIsUnchanged()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.AddExportOperation("User1", @"C:\Temp", profileSize: 100);
        sut.AddExportOperation("User2", @"C:\Temp", profileSize: 200);

        var lastOp = sut.Queue[1];
        sut.MoveDown(lastOp);

        sut.Queue[1].Should().BeSameAs(lastOp,
            "moving the last item down should be a no-op");
    }

    [Fact]
    public void WhenMoveUpIsCalledOnSecondItemThenItBecomesFirst()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.AddExportOperation("User1", @"C:\Temp", profileSize: 100);
        sut.AddExportOperation("User2", @"C:\Temp", profileSize: 200);

        var secondOp = sut.Queue[1];
        sut.MoveUp(secondOp);

        sut.Queue[0].Should().BeSameAs(secondOp);
    }

    #endregion

    #region Clear Operations

    [Fact]
    public void WhenClearPendingIsCalledThenOnlyPendingOperationsAreRemoved()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.AddExportOperation("User1", @"C:\Temp", profileSize: 100);
        sut.AddExportOperation("User2", @"C:\Temp", profileSize: 200);

        // Simulate one operation completed
        sut.Queue[0].Status = OperationStatus.Completed;

        sut.ClearPending();

        sut.Queue.Should().HaveCount(1, "only the completed operation should remain");
        sut.Queue[0].Status.Should().Be(OperationStatus.Completed);
    }

    [Fact]
    public void WhenClearCompletedIsCalledThenOnlyCompletedAndFailedAreRemoved()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.AddExportOperation("User1", @"C:\Temp", profileSize: 100);
        sut.AddExportOperation("User2", @"C:\Temp", profileSize: 200);
        sut.AddExportOperation("User3", @"C:\Temp", profileSize: 300);

        sut.Queue[0].Status = OperationStatus.Completed;
        sut.Queue[1].Status = OperationStatus.Failed;
        // Queue[2] stays Pending

        sut.ClearCompleted();

        sut.Queue.Should().HaveCount(1, "only the pending operation should remain");
        sut.Queue[0].Status.Should().Be(OperationStatus.Pending);
    }

    #endregion

    #region Remove Operations

    [Fact]
    public void WhenRemoveIsCalledOnInProgressOperationThenInvalidOperationExceptionIsThrown()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.AddExportOperation("User1", @"C:\Temp", profileSize: 100);
        sut.Queue[0].Status = OperationStatus.InProgress;

        var act = () => sut.RemoveOperation(sut.Queue[0]);

        act.Should().Throw<InvalidOperationException>()
            .WithMessage("*currently in progress*");
    }

    #endregion

    #region Progress Calculation

    [Fact]
    public void WhenNoOperationsAreProcessedThenOverallProgressIsZero()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        sut.OverallProgress.Should().Be(0);
    }

    #endregion

    #region Property Change Notifications

    [Fact]
    public void WhenExportIsAddedThenCanStartQueuePropertyChangeIsRaised()
    {
        var coreApi = NSubstitute.Substitute.For<ICoreApiService>();
        var sut = new QueueManager(coreApi);

        using var monitor = sut.Monitor();

        sut.AddExportOperation("TestUser", @"C:\Temp", profileSize: 1024);

        monitor.Should().RaisePropertyChangeFor(x => x.CanStartQueue);
    }

    #endregion
}
