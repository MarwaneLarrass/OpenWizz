using FluentAssertions;
using OpenWizz.Tests.Infrastructure;
using OpenWizz.UI.Models;

namespace OpenWizz.Tests.Core;

/// <summary>
/// Tests for error code propagation from the native C++ engine to typed .NET exceptions.
/// <para>
/// The C++ migration engine communicates errors through:
/// <list type="bullet">
///   <item>Win32 error codes (HRESULT / <c>GetLastError()</c> values)</item>
///   <item>OpenWizz <see cref="ErrorCode"/> enum (defined in <c>ErrorHandling.hpp</c>)</item>
/// </list>
/// The managed layer must map each to a meaningful, catchable exception type
/// so the UI and queue manager can react appropriately (retry, abort, display message).
/// </para>
/// </summary>
public class ErrorPropagationTests
{
    #region Win32 Error → Exception Mapping

    [Fact]
    public void WhenErrorAccessDeniedThenUnauthorizedAccessExceptionIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(Win32ErrorMapper.ERROR_ACCESS_DENIED);

        ex.Should().BeOfType<UnauthorizedAccessException>();
    }

    [Fact]
    public void WhenErrorFileNotFoundThenFileNotFoundExceptionIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(Win32ErrorMapper.ERROR_FILE_NOT_FOUND);

        ex.Should().BeOfType<FileNotFoundException>();
    }

    [Fact]
    public void WhenErrorDiskFullThenIOExceptionWithDiskSpaceMessageIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(Win32ErrorMapper.ERROR_DISK_FULL, "Export failed");

        ex.Should().BeOfType<IOException>();
        ex.Message.Should().Contain("disk space");
    }

    [Fact]
    public void WhenErrorHandleDiskFullThenIOExceptionIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(Win32ErrorMapper.ERROR_HANDLE_DISK_FULL);

        ex.Should().BeOfType<IOException>();
    }

    [Fact]
    public void WhenErrorSharingViolationThenIOExceptionWithLockedMessageIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(Win32ErrorMapper.ERROR_SHARING_VIOLATION);

        ex.Should().BeOfType<IOException>();
        ex.Message.Should().Contain("locked");
    }

    [Fact]
    public void WhenErrorLockViolationThenIOExceptionIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(Win32ErrorMapper.ERROR_LOCK_VIOLATION);

        ex.Should().BeOfType<IOException>();
    }

    [Fact]
    public void WhenErrorPrivilegeNotHeldThenUnauthorizedAccessExceptionIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(Win32ErrorMapper.ERROR_PRIVILEGE_NOT_HELD);

        ex.Should().BeOfType<UnauthorizedAccessException>();
        ex.Message.Should().Contain("privilege");
    }

    [Fact]
    public void WhenErrorOutOfMemoryThenOutOfMemoryExceptionIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(Win32ErrorMapper.ERROR_NOT_ENOUGH_MEMORY);

        ex.Should().BeOfType<OutOfMemoryException>();
    }

    [Fact]
    public void WhenErrorCancelledThenOperationCanceledExceptionIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(Win32ErrorMapper.ERROR_CANCELLED);

        ex.Should().BeOfType<OperationCanceledException>();
    }

    [Fact]
    public void WhenErrorInvalidParameterThenArgumentExceptionIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(Win32ErrorMapper.ERROR_INVALID_PARAMETER);

        ex.Should().BeOfType<ArgumentException>();
    }

    [Fact]
    public void WhenUnknownWin32ErrorThenInvalidOperationExceptionWithCodeIsReturned()
    {
        var ex = Win32ErrorMapper.MapWin32Error(99999, "Unknown native error");

        ex.Should().BeOfType<InvalidOperationException>();
        ex.Message.Should().Contain("99999");
    }

    [Fact]
    public void WhenContextIsProvidedThenExceptionMessageContainsContext()
    {
        var ex = Win32ErrorMapper.MapWin32Error(
            Win32ErrorMapper.ERROR_ACCESS_DENIED,
            "Failed to read NTUSER.DAT during export");

        ex.Message.Should().Contain("NTUSER.DAT");
    }

    #endregion

    #region OpenWizz ErrorCode → Exception Mapping

    [Theory]
    [InlineData(ErrorCode.PROFILE_NOT_FOUND, typeof(FileNotFoundException))]
    [InlineData(ErrorCode.FILE_NOT_FOUND, typeof(FileNotFoundException))]
    [InlineData(ErrorCode.DIRECTORY_NOT_FOUND, typeof(FileNotFoundException))]
    [InlineData(ErrorCode.PROFILE_ACCESS_DENIED, typeof(UnauthorizedAccessException))]
    [InlineData(ErrorCode.FILE_ACCESS_DENIED, typeof(UnauthorizedAccessException))]
    [InlineData(ErrorCode.REGISTRY_ACCESS_DENIED, typeof(UnauthorizedAccessException))]
    [InlineData(ErrorCode.ACCESS_DENIED, typeof(UnauthorizedAccessException))]
    [InlineData(ErrorCode.INSUFFICIENT_PRIVILEGES, typeof(UnauthorizedAccessException))]
    [InlineData(ErrorCode.PRIVILEGE_NOT_HELD, typeof(UnauthorizedAccessException))]
    [InlineData(ErrorCode.INSUFFICIENT_DISK_SPACE, typeof(IOException))]
    [InlineData(ErrorCode.FILE_IO_ERROR, typeof(IOException))]
    [InlineData(ErrorCode.DIRECTORY_CREATE_FAILED, typeof(IOException))]
    [InlineData(ErrorCode.PROFILE_IN_USE, typeof(IOException))]
    [InlineData(ErrorCode.ARCHIVE_CREATE_FAILED, typeof(InvalidOperationException))]
    [InlineData(ErrorCode.ARCHIVE_EXTRACT_FAILED, typeof(InvalidOperationException))]
    [InlineData(ErrorCode.ARCHIVE_CORRUPTED, typeof(InvalidOperationException))]
    [InlineData(ErrorCode.ARCHIVE_PASSWORD_REQUIRED, typeof(UnauthorizedAccessException))]
    [InlineData(ErrorCode.PROFILE_CORRUPTED, typeof(InvalidDataException))]
    [InlineData(ErrorCode.VSS_NOT_AVAILABLE, typeof(InvalidOperationException))]
    [InlineData(ErrorCode.VSS_SNAPSHOT_FAILED, typeof(InvalidOperationException))]
    [InlineData(ErrorCode.OPERATION_CANCELLED, typeof(OperationCanceledException))]
    [InlineData(ErrorCode.OUT_OF_MEMORY, typeof(OutOfMemoryException))]
    [InlineData(ErrorCode.TIMEOUT, typeof(TimeoutException))]
    [InlineData(ErrorCode.INVALID_PARAMETER, typeof(ArgumentException))]
    [InlineData(ErrorCode.NOT_IMPLEMENTED, typeof(NotSupportedException))]
    [InlineData(ErrorCode.GENERIC_FAILURE, typeof(InvalidOperationException))]
    public void WhenErrorCodeIsMappedThenCorrectExceptionTypeIsReturned(
        ErrorCode errorCode, Type expectedExceptionType)
    {
        var ex = Win32ErrorMapper.MapErrorCode(errorCode);

        ex.Should().BeOfType(expectedExceptionType,
            $"ErrorCode.{errorCode} must map to {expectedExceptionType.Name}");
    }

    [Fact]
    public void WhenCustomMessageIsProvidedToErrorCodeMapperThenItAppearsInException()
    {
        var ex = Win32ErrorMapper.MapErrorCode(
            ErrorCode.ARCHIVE_PASSWORD_REQUIRED,
            "Profile archive 'backup_2025.wizz' requires decryption password");

        ex.Message.Should().Contain("backup_2025.wizz");
    }

    #endregion

    #region ErrorCode Enum Completeness

    [Fact]
    public void WhenAllErrorCodesAreMappedThenNoneReturnBaseException()
    {
        var allCodes = Enum.GetValues<ErrorCode>();

        foreach (var code in allCodes)
        {
            var ex = Win32ErrorMapper.MapErrorCode(code);

            ex.Should().NotBeNull($"ErrorCode.{code} must produce an exception");
            ex.GetType().Should().NotBe(typeof(Exception),
                $"ErrorCode.{code} should map to a specific exception type, not base Exception");
        }
    }

    #endregion

    #region Critical Error Scenarios

    [Fact]
    public void WhenRegistryHiveLoadFailsThenExceptionContainsRegistryContext()
    {
        var ex = Win32ErrorMapper.MapErrorCode(
            ErrorCode.REGISTRY_HIVE_LOAD_FAILED,
            "Failed to load NTUSER.DAT: file is locked by another process");

        ex.Should().BeOfType<InvalidOperationException>();
        ex.Message.Should().Contain("NTUSER.DAT");
    }

    [Fact]
    public void WhenVssSnapshotFailsThenExceptionMessageIsActionable()
    {
        var ex = Win32ErrorMapper.MapErrorCode(
            ErrorCode.VSS_SNAPSHOT_FAILED,
            "VSS writer timeout after 120s — check Volume Shadow Copy service status");

        ex.Message.Should().Contain("VSS");
        ex.Message.Should().Contain("Shadow Copy");
    }

    [Fact]
    public void WhenDiskFullErrorOccursDuringExportThenIOExceptionContainsSizeInfo()
    {
        var ex = Win32ErrorMapper.MapErrorCode(
            ErrorCode.INSUFFICIENT_DISK_SPACE,
            "Need 4.2 GB but only 1.1 GB available on D:\\");

        ex.Should().BeOfType<IOException>();
        ex.Message.Should().Contain("4.2 GB");
    }

    #endregion
}
