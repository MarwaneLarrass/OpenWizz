using System.ComponentModel;
using System.Runtime.InteropServices;
using OpenWizz.UI.Models;

namespace OpenWizz.Tests.Infrastructure;

/// <summary>
/// Maps Win32 / HRESULT error codes and OpenWizz <see cref="ErrorCode"/> values
/// to strongly-typed .NET exceptions.
/// <para>
/// The native C++ engine communicates failures through integer error codes
/// in <see cref="NativeMigrationResult"/> and <see cref="NativeError"/>.
/// This mapper ensures the C# layer surfaces meaningful exceptions
/// instead of opaque numeric values.
/// </para>
/// </summary>
public static class Win32ErrorMapper
{
    // Standard Win32 error constants used by the C++ migration engine
    public const int ERROR_SUCCESS = 0;
    public const int ERROR_FILE_NOT_FOUND = 2;
    public const int ERROR_ACCESS_DENIED = 5;
    public const int ERROR_NOT_ENOUGH_MEMORY = 8;
    public const int ERROR_OUTOFMEMORY = 14;
    public const int ERROR_WRITE_PROTECT = 19;
    public const int ERROR_BAD_LENGTH = 24;
    public const int ERROR_SHARING_VIOLATION = 32;
    public const int ERROR_LOCK_VIOLATION = 33;
    public const int ERROR_HANDLE_DISK_FULL = 39;
    public const int ERROR_FILE_EXISTS = 80;
    public const int ERROR_INVALID_PARAMETER = 87;
    public const int ERROR_DISK_FULL = 112;
    public const int ERROR_INSUFFICIENT_BUFFER = 122;
    public const int ERROR_ALREADY_EXISTS = 183;
    public const int ERROR_CANCELLED = 1223;
    public const int ERROR_PRIVILEGE_NOT_HELD = 1314;
    public const int ERROR_NONE_MAPPED = 1332;

    /// <summary>
    /// Converts a Win32 error code to the most appropriate .NET exception.
    /// </summary>
    /// <param name="win32Error">Win32 error code from the native engine.</param>
    /// <param name="context">Optional context string included in the exception message.</param>
    /// <returns>A strongly-typed exception matching the error code.</returns>
    public static Exception MapWin32Error(int win32Error, string? context = null)
    {
        var message = context ?? new Win32Exception(win32Error).Message;

        return win32Error switch
        {
            ERROR_FILE_NOT_FOUND => new FileNotFoundException(message),
            ERROR_ACCESS_DENIED => new UnauthorizedAccessException(message),
            ERROR_PRIVILEGE_NOT_HELD => new UnauthorizedAccessException(
                $"Required privilege not held. {message}"),
            ERROR_NOT_ENOUGH_MEMORY or ERROR_OUTOFMEMORY => new OutOfMemoryException(message),
            ERROR_DISK_FULL or ERROR_HANDLE_DISK_FULL => new IOException(
                $"Insufficient disk space. {message}"),
            ERROR_SHARING_VIOLATION or ERROR_LOCK_VIOLATION => new IOException(
                $"File is locked by another process. {message}"),
            ERROR_CANCELLED => new OperationCanceledException(message),
            ERROR_INVALID_PARAMETER or ERROR_BAD_LENGTH => new ArgumentException(message),
            _ => new InvalidOperationException(
                $"Native operation failed with Win32 error {win32Error}: {message}")
        };
    }

    /// <summary>
    /// Converts an OpenWizz <see cref="ErrorCode"/> to the most appropriate .NET exception.
    /// </summary>
    public static Exception MapErrorCode(ErrorCode errorCode, string? message = null)
    {
        var msg = message ?? $"Operation failed: {errorCode}";

        return errorCode switch
        {
            ErrorCode.PROFILE_NOT_FOUND or ErrorCode.FILE_NOT_FOUND or ErrorCode.DIRECTORY_NOT_FOUND
                => new FileNotFoundException(msg),

            ErrorCode.PROFILE_ACCESS_DENIED or ErrorCode.FILE_ACCESS_DENIED
            or ErrorCode.REGISTRY_ACCESS_DENIED or ErrorCode.ACCESS_DENIED
                => new UnauthorizedAccessException(msg),

            ErrorCode.INSUFFICIENT_PRIVILEGES or ErrorCode.PRIVILEGE_NOT_HELD
                => new UnauthorizedAccessException($"Elevated privileges required. {msg}"),

            ErrorCode.INSUFFICIENT_DISK_SPACE
                => new IOException($"Insufficient disk space. {msg}"),

            ErrorCode.FILE_IO_ERROR or ErrorCode.DIRECTORY_CREATE_FAILED
                => new IOException(msg),

            ErrorCode.ARCHIVE_CREATE_FAILED or ErrorCode.ARCHIVE_EXTRACT_FAILED
            or ErrorCode.ARCHIVE_CORRUPTED or ErrorCode.ARCHIVE_FORMAT_UNSUPPORTED
                => new InvalidOperationException(msg),

            ErrorCode.ARCHIVE_PASSWORD_REQUIRED
                => new UnauthorizedAccessException($"Archive is encrypted. {msg}"),

            ErrorCode.PROFILE_IN_USE
                => new IOException($"Profile is currently in use. {msg}"),

            ErrorCode.PROFILE_CORRUPTED
                => new InvalidDataException($"Profile data is corrupted. {msg}"),

            ErrorCode.REGISTRY_HIVE_LOAD_FAILED or ErrorCode.REGISTRY_OPERATION_FAILED
            or ErrorCode.REGISTRY_KEY_NOT_FOUND or ErrorCode.REGISTRY_VALUE_NOT_FOUND
                => new InvalidOperationException($"Registry operation failed. {msg}"),

            ErrorCode.VSS_NOT_AVAILABLE or ErrorCode.VSS_SNAPSHOT_FAILED
            or ErrorCode.VSS_NOT_SUPPORTED
                => new InvalidOperationException($"Volume Shadow Copy unavailable. {msg}"),

            ErrorCode.OPERATION_CANCELLED
                => new OperationCanceledException(msg),

            ErrorCode.OUT_OF_MEMORY
                => new OutOfMemoryException(msg),

            ErrorCode.TIMEOUT
                => new TimeoutException(msg),

            ErrorCode.INVALID_PARAMETER
                => new ArgumentException(msg),

            ErrorCode.NOT_IMPLEMENTED
                => new NotSupportedException(msg),

            _ => new InvalidOperationException(msg)
        };
    }
}
