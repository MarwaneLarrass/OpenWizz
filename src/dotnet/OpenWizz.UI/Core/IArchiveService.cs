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

namespace OpenWizz.Core;

/// <summary>
/// Event arguments for archive progress updates.
/// </summary>
public sealed class ArchiveProgressEventArgs : EventArgs
{
    public int PercentComplete { get; init; }
    public string? CurrentFile { get; init; }
    public long BytesProcessed { get; init; }
    public long TotalBytes { get; init; }
    public int FilesProcessed { get; init; }
    public int TotalFiles { get; init; }
}

/// <summary>
/// Interface for archive operations (compression/decompression).
/// </summary>
/// <remarks>
/// <para>
/// This service handles:
/// - Creating compressed archives from directories or file lists
/// - Extracting archives to target directories
/// - Archive validation and integrity checking
/// - Password-based encryption (for supported formats)
/// </para>
/// <para>
/// Supported formats depend on implementation but typically include:
/// - ZIP (Windows built-in, good compatibility)
/// - 7-Zip (best compression ratio)
/// - WizzSecure (custom format with encryption)
/// </para>
/// </remarks>
public interface IArchiveService
{
    #region Events

    /// <summary>
    /// Raised when archive operation progress changes.
    /// </summary>
    event EventHandler<ArchiveProgressEventArgs>? ProgressChanged;

    #endregion

    #region Properties

    /// <summary>
    /// Gets the supported archive formats.
    /// </summary>
    IReadOnlyList<ArchiveFormat> SupportedFormats { get; }

    /// <summary>
    /// Gets whether 7-Zip compression is available.
    /// </summary>
    bool IsSevenZipAvailable { get; }

    #endregion

    #region Archive Creation

    /// <summary>
    /// Create an archive from a directory.
    /// </summary>
    /// <param name="sourceDirectory">Directory to archive</param>
    /// <param name="archivePath">Output archive path</param>
    /// <param name="options">Archive options</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>Information about the created archive</returns>
    Task<ArchiveInfo> CreateArchiveAsync(
        string sourceDirectory,
        string archivePath,
        ArchiveOptions? options = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Create an archive from specific files.
    /// </summary>
    /// <param name="files">Files to include (full paths)</param>
    /// <param name="basePath">Base path for relative paths in archive</param>
    /// <param name="archivePath">Output archive path</param>
    /// <param name="options">Archive options</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>Information about the created archive</returns>
    Task<ArchiveInfo> CreateArchiveFromFilesAsync(
        IEnumerable<string> files,
        string basePath,
        string archivePath,
        ArchiveOptions? options = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Create an archive using a streaming approach (for large profiles).
    /// </summary>
    /// <param name="sourceDirectory">Directory to archive</param>
    /// <param name="outputStream">Output stream</param>
    /// <param name="options">Archive options</param>
    /// <param name="cancellationToken">Cancellation token</param>
    /// <returns>Size of the created archive</returns>
    Task<long> CreateArchiveToStreamAsync(
        string sourceDirectory,
        Stream outputStream,
        ArchiveOptions? options = null,
        CancellationToken cancellationToken = default);

    #endregion

    #region Archive Extraction

    /// <summary>
    /// Extract an archive to a directory.
    /// </summary>
    /// <param name="archivePath">Archive to extract</param>
    /// <param name="destinationDirectory">Destination directory</param>
    /// <param name="password">Password for encrypted archives</param>
    /// <param name="cancellationToken">Cancellation token</param>
    Task ExtractArchiveAsync(
        string archivePath,
        string destinationDirectory,
        string? password = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Extract an archive from a stream.
    /// </summary>
    /// <param name="archiveStream">Archive stream</param>
    /// <param name="destinationDirectory">Destination directory</param>
    /// <param name="password">Password for encrypted archives</param>
    /// <param name="cancellationToken">Cancellation token</param>
    Task ExtractArchiveFromStreamAsync(
        Stream archiveStream,
        string destinationDirectory,
        string? password = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Extract a single file from an archive.
    /// </summary>
    /// <param name="archivePath">Archive path</param>
    /// <param name="entryPath">Path of the entry within the archive</param>
    /// <param name="destinationPath">Destination file path</param>
    /// <param name="password">Password for encrypted archives</param>
    /// <param name="cancellationToken">Cancellation token</param>
    Task ExtractFileAsync(
        string archivePath,
        string entryPath,
        string destinationPath,
        string? password = null,
        CancellationToken cancellationToken = default);

    #endregion

    #region Archive Information

    /// <summary>
    /// Get information about an archive without extracting it.
    /// </summary>
    /// <param name="archivePath">Archive path</param>
    /// <returns>Archive information</returns>
    ArchiveInfo GetArchiveInfo(string archivePath);

    /// <summary>
    /// List all entries in an archive.
    /// </summary>
    /// <param name="archivePath">Archive path</param>
    /// <param name="password">Password for encrypted archives</param>
    /// <returns>Collection of entry paths</returns>
    IReadOnlyList<string> ListEntries(string archivePath, string? password = null);

    /// <summary>
    /// Check if an archive is encrypted.
    /// </summary>
    /// <param name="archivePath">Archive path</param>
    /// <returns>True if the archive is encrypted</returns>
    bool IsEncrypted(string archivePath);

    /// <summary>
    /// Verify the integrity of an archive.
    /// </summary>
    /// <param name="archivePath">Archive path</param>
    /// <param name="password">Password for encrypted archives</param>
    /// <returns>True if the archive is valid</returns>
    bool VerifyArchive(string archivePath, string? password = null);

    /// <summary>
    /// Test if a password is correct for an encrypted archive.
    /// </summary>
    /// <param name="archivePath">Archive path</param>
    /// <param name="password">Password to test</param>
    /// <returns>True if the password is correct</returns>
    bool TestPassword(string archivePath, string password);

    #endregion

    #region Utility

    /// <summary>
    /// Get the recommended file extension for a format.
    /// </summary>
    /// <param name="format">Archive format</param>
    /// <returns>File extension (e.g., ".zip", ".7z")</returns>
    string GetFileExtension(ArchiveFormat format);

    /// <summary>
    /// Detect the format of an archive from its path or content.
    /// </summary>
    /// <param name="archivePath">Archive path</param>
    /// <returns>Detected format or null if unknown</returns>
    ArchiveFormat? DetectFormat(string archivePath);

    /// <summary>
    /// Estimate the compressed size of a directory.
    /// </summary>
    /// <param name="sourceDirectory">Directory to estimate</param>
    /// <param name="level">Compression level</param>
    /// <returns>Estimated compressed size in bytes</returns>
    long EstimateCompressedSize(string sourceDirectory, CompressionLevel level);

    #endregion
}

/// <summary>
/// Extension methods for IArchiveService
/// </summary>
public static class ArchiveServiceExtensions
{
    /// <summary>
    /// Create an archive with simple progress reporting.
    /// </summary>
    public static async Task<ArchiveInfo> CreateArchiveAsync(
        this IArchiveService service,
        string sourceDirectory,
        string archivePath,
        IProgress<int>? progress,
        ArchiveOptions? options = null,
        CancellationToken cancellationToken = default)
    {
        if (progress != null)
        {
            service.ProgressChanged += (_, e) => progress.Report(e.PercentComplete);
        }

        return await service.CreateArchiveAsync(sourceDirectory, archivePath, options, cancellationToken);
    }

    /// <summary>
    /// Extract an archive with simple progress reporting.
    /// </summary>
    public static async Task ExtractArchiveAsync(
        this IArchiveService service,
        string archivePath,
        string destinationDirectory,
        IProgress<int>? progress,
        string? password = null,
        CancellationToken cancellationToken = default)
    {
        if (progress != null)
        {
            service.ProgressChanged += (_, e) => progress.Report(e.PercentComplete);
        }

        await service.ExtractArchiveAsync(archivePath, destinationDirectory, password, cancellationToken);
    }

    /// <summary>
    /// Create a password-protected archive.
    /// </summary>
    public static Task<ArchiveInfo> CreateEncryptedArchiveAsync(
        this IArchiveService service,
        string sourceDirectory,
        string archivePath,
        string password,
        CompressionLevel level = CompressionLevel.Normal,
        CancellationToken cancellationToken = default)
    {
        var options = new ArchiveOptions
        {
            Format = ArchiveFormat.SevenZip,
            Level = level,
            Password = password,
            EncryptFileNames = true
        };

        return service.CreateArchiveAsync(sourceDirectory, archivePath, options, cancellationToken);
    }
}
