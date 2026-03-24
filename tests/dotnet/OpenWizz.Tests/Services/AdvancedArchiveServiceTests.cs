/*
    Copyright (C) 2024-2026 OpenWizz Contributors

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.
*/

// IDE0059 / IDE0039: Skipped test methods contain placeholder variables and lambdas
// that document intended test behavior but are never executed. Suppressed file-wide.
#pragma warning disable IDE0059
#pragma warning disable IDE0039

using FluentAssertions;
using FluentAssertions.Primitives;
using OpenWizz.UI.Interop;
using OpenWizz.UI.Services;
using System;
using System.IO;
using System.Threading.Tasks;
using Xunit;

namespace OpenWizz.UI.Services.UnitTests
{
    public class FileConflictTests
    {
        /// <summary>
        /// Verifies that the IsSourceLarger property correctly compares SourceSize and DestSize.
        /// Tests various edge cases including minimum values (0), maximum values (ulong.MaxValue),
        /// equal values, and typical comparison scenarios to ensure correct greater-than logic.
        /// Expected result is true when SourceSize > DestSize, false otherwise.
        /// </summary>
        /// <param name = "sourceSize">The size of the source file in bytes.</param>
        /// <param name = "destSize">The size of the destination file in bytes.</param>
        /// <param name = "expectedResult">Expected result: true if source is larger, false otherwise.</param>
        [Theory]
        [InlineData(100ul, 50ul, true)]
        [InlineData(50ul, 100ul, false)]
        [InlineData(100ul, 100ul, false)]
        [InlineData(ulong.MaxValue, 0ul, true)]
        [InlineData(0ul, ulong.MaxValue, false)]
        [InlineData(ulong.MaxValue, ulong.MaxValue, false)]
        [InlineData(0ul, 0ul, false)]
        [InlineData(1ul, 0ul, true)]
        [InlineData(0ul, 1ul, false)]
        public void IsSourceLarger_WithVariousSourceAndDestSizes_ReturnsExpectedComparison(ulong sourceSize, ulong destSize, bool expectedResult)
        {
            // Arrange
            var fileConflict = new FileConflict(SourcePath: "/source/file.txt", DestinationPath: "/dest/file.txt", RelativePath: "file.txt", Type: ConflictType.FileExists, Action: ConflictAction.Skip, SourceSize: sourceSize, SourceModifiedTime: DateTimeOffset.UtcNow, SourceIsDirectory: false, DestSize: destSize, DestModifiedTime: DateTimeOffset.UtcNow, DestIsDirectory: false);
            // Act
            var result = fileConflict.IsSourceLarger;
            // Assert
            result.Should().Be(expectedResult);
        }

        /// <summary>
        /// Tests that IsSourceNewer returns true when source modification time is later than destination modification time.
        /// </summary>
        /// <param name = "sourceTicksOffset">Ticks offset for source modified time from a base time.</param>
        /// <param name = "destTicksOffset">Ticks offset for destination modified time from a base time.</param>
        /// <param name = "expectedIsSourceNewer">Expected result of IsSourceNewer property.</param>
        [Theory]
        [MemberData(nameof(GetIsSourceNewerTestData))]
        public void IsSourceNewer_WithVariousTimestamps_ReturnsExpectedResult(long sourceTicksOffset, long destTicksOffset, bool expectedIsSourceNewer)
        {
            // Arrange
            var baseTime = new DateTimeOffset(2024, 1, 1, 12, 0, 0, TimeSpan.Zero);
            var sourceModifiedTime = baseTime.AddTicks(sourceTicksOffset);
            var destModifiedTime = baseTime.AddTicks(destTicksOffset);
            var fileConflict = new FileConflict(SourcePath: "/source/file.txt", DestinationPath: "/dest/file.txt", RelativePath: "file.txt", Type: ConflictType.FileExists, Action: ConflictAction.Skip, SourceSize: 1024, SourceModifiedTime: sourceModifiedTime, SourceIsDirectory: false, DestSize: 2048, DestModifiedTime: destModifiedTime, DestIsDirectory: false);
            // Act
            var result = fileConflict.IsSourceNewer;
            // Assert
            result.Should().Be(expectedIsSourceNewer);
        }

        /// <summary>
        /// Tests that IsSourceNewer correctly handles extreme DateTimeOffset values.
        /// </summary>
        /// <param name = "sourceTime">Source modification time.</param>
        /// <param name = "destTime">Destination modification time.</param>
        /// <param name = "expectedIsSourceNewer">Expected result of IsSourceNewer property.</param>
        [Theory]
        [MemberData(nameof(GetExtremeDateTimeOffsetTestData))]
        public void IsSourceNewer_WithExtremeDateTimeOffsetValues_ReturnsExpectedResult(DateTimeOffset sourceTime, DateTimeOffset destTime, bool expectedIsSourceNewer)
        {
            // Arrange
            var fileConflict = new FileConflict(SourcePath: "/source/file.txt", DestinationPath: "/dest/file.txt", RelativePath: "file.txt", Type: ConflictType.FileExists, Action: ConflictAction.Skip, SourceSize: 1024, SourceModifiedTime: sourceTime, SourceIsDirectory: false, DestSize: 2048, DestModifiedTime: destTime, DestIsDirectory: false);
            // Act
            var result = fileConflict.IsSourceNewer;
            // Assert
            result.Should().Be(expectedIsSourceNewer);
        }

        /// <summary>
        /// Tests that IsSourceNewer correctly handles timestamps with different timezone offsets but representing different instants.
        /// </summary>
        [Fact]
        public void IsSourceNewer_WithDifferentTimezonesAndSourceNewer_ReturnsTrue()
        {
            // Arrange - Source is 1 hour later in UTC time, even though offsets differ
            var sourceTime = new DateTimeOffset(2024, 1, 1, 14, 0, 0, TimeSpan.FromHours(2)); // 12:00 UTC
            var destTime = new DateTimeOffset(2024, 1, 1, 10, 0, 0, TimeSpan.FromHours(-1)); // 11:00 UTC
            var fileConflict = new FileConflict(SourcePath: "/source/file.txt", DestinationPath: "/dest/file.txt", RelativePath: "file.txt", Type: ConflictType.FileExists, Action: ConflictAction.Skip, SourceSize: 1024, SourceModifiedTime: sourceTime, SourceIsDirectory: false, DestSize: 2048, DestModifiedTime: destTime, DestIsDirectory: false);
            // Act
            var result = fileConflict.IsSourceNewer;
            // Assert
            result.Should().BeTrue();
        }

        /// <summary>
        /// Tests that IsSourceNewer returns false when timestamps represent the same instant in different timezones.
        /// </summary>
        [Fact]
        public void IsSourceNewer_WithSameInstantDifferentTimezones_ReturnsFalse()
        {
            // Arrange - Same instant in UTC, different timezone offsets
            var sourceTime = new DateTimeOffset(2024, 1, 1, 14, 0, 0, TimeSpan.FromHours(2)); // 12:00 UTC
            var destTime = new DateTimeOffset(2024, 1, 1, 7, 0, 0, TimeSpan.FromHours(-5)); // 12:00 UTC
            var fileConflict = new FileConflict(SourcePath: "/source/file.txt", DestinationPath: "/dest/file.txt", RelativePath: "file.txt", Type: ConflictType.FileExists, Action: ConflictAction.Skip, SourceSize: 1024, SourceModifiedTime: sourceTime, SourceIsDirectory: false, DestSize: 2048, DestModifiedTime: destTime, DestIsDirectory: false);
            // Act
            var result = fileConflict.IsSourceNewer;
            // Assert
            result.Should().BeFalse();
        }

        public static TheoryData<long, long, bool> GetIsSourceNewerTestData()
        {
            return new TheoryData<long, long, bool>
            {
                // Source is 1 hour newer
                {
                    TimeSpan.FromHours(1).Ticks,
                    0,
                    true
                },
                // Source is 1 day newer
                {
                    TimeSpan.FromDays(1).Ticks,
                    0,
                    true
                },
                // Source is 1 tick newer
                {
                    1,
                    0,
                    true
                },
                // Source is 1 hour older
                {
                    0,
                    TimeSpan.FromHours(1).Ticks,
                    false
                },
                // Source is 1 day older
                {
                    0,
                    TimeSpan.FromDays(1).Ticks,
                    false
                },
                // Source is 1 tick older
                {
                    0,
                    1,
                    false
                },
                // Times are equal
                {
                    0,
                    0,
                    false
                },
                // Source is 1 second newer
                {
                    TimeSpan.FromSeconds(1).Ticks,
                    0,
                    true
                },
                // Source is 1 millisecond newer
                {
                    TimeSpan.FromMilliseconds(1).Ticks,
                    0,
                    true
                }
            };
        }

        public static TheoryData<DateTimeOffset, DateTimeOffset, bool> GetExtremeDateTimeOffsetTestData()
        {
            return new TheoryData<DateTimeOffset, DateTimeOffset, bool>
            {
                // Source at MaxValue, Dest at MinValue
                {
                    DateTimeOffset.MaxValue,
                    DateTimeOffset.MinValue,
                    true
                },
                // Source at MinValue, Dest at MaxValue
                {
                    DateTimeOffset.MinValue,
                    DateTimeOffset.MaxValue,
                    false
                },
                // Both at MinValue
                {
                    DateTimeOffset.MinValue,
                    DateTimeOffset.MinValue,
                    false
                },
                // Both at MaxValue
                {
                    DateTimeOffset.MaxValue,
                    DateTimeOffset.MaxValue,
                    false
                },
                // Source at MaxValue, Dest one tick before MaxValue
                {
                    DateTimeOffset.MaxValue,
                    DateTimeOffset.MaxValue.AddTicks(-1),
                    true
                },
                // Source one tick after MinValue, Dest at MinValue
                {
                    DateTimeOffset.MinValue.AddTicks(1),
                    DateTimeOffset.MinValue,
                    true
                }
            };
        }
    }
}

namespace OpenWizz.UI.Services.UnitTests
{
    /// <summary>
    /// Tests for AdvancedArchiveService.InitializeParallelOperations method.
    /// Note: These are integration tests as the method calls P/Invoke static methods that cannot be mocked.
    /// </summary>
    public class AdvancedArchiveServiceTests : IDisposable
    {
        private sealed class TestableAdvancedArchiveService : AdvancedArchiveService
        {
            public int CreateManifestReturnCode { get; set; }
            public int CreateIncrementalReturnCode { get; set; }
            public int VerifyArchiveReturnCode { get; set; }
            public int TestExtractionReturnCode { get; set; }
            public Exception? CreateManifestException { get; set; }
            public Exception? CreateIncrementalException { get; set; }
            public Exception? VerifyArchiveException { get; set; }
            public Exception? TestExtractionException { get; set; }
            public string? LastManifestSourcePath { get; private set; }
            public string? LastManifestProfileName { get; private set; }
            public string? LastManifestOutputPath { get; private set; }
            public string? LastVerifyArchivePath { get; private set; }
            public int LastVerifyLevel { get; private set; }
            public string? LastTestExtractionArchivePath { get; private set; }
            public string? LastTestExtractionPassword { get; private set; }
            public NativeAdvancedFeatures.ExportedVerifyResult VerifyArchiveResult { get; set; }
            public NativeAdvancedFeatures.ExportedVerifyResult TestExtractionResult { get; set; }
            public NativeAdvancedFeatures.ExportedIncrementalResult CreateIncrementalResult { get; set; }

            protected override int NativeArchiveVerifierVerify(
                string archivePath,
                int verificationLevel,
                out NativeAdvancedFeatures.ExportedVerifyResult result)
            {
                if (VerifyArchiveException is not null)
                {
                    throw VerifyArchiveException;
                }

                LastVerifyArchivePath = archivePath;
                LastVerifyLevel = verificationLevel;
                result = VerifyArchiveResult;
                return VerifyArchiveReturnCode;
            }

            protected override int NativeArchiveVerifierTestExtraction(
                string archivePath,
                string? password,
                out NativeAdvancedFeatures.ExportedVerifyResult result)
            {
                if (TestExtractionException is not null)
                {
                    throw TestExtractionException;
                }

                LastTestExtractionArchivePath = archivePath;
                LastTestExtractionPassword = password;
                result = TestExtractionResult;
                return TestExtractionReturnCode;
            }

            protected override int NativeIncrementalBackupCreateManifest(string sourcePath, string profileName, string outputPath)
            {
                if (CreateManifestException is not null)
                {
                    throw CreateManifestException;
                }

                LastManifestSourcePath = sourcePath;
                LastManifestProfileName = profileName;
                LastManifestOutputPath = outputPath;
                return CreateManifestReturnCode;
            }

            protected override int NativeIncrementalBackupCreateIncremental(
                string sourcePath,
                string destPath,
                string previousManifestPath,
                out NativeAdvancedFeatures.ExportedIncrementalResult result)
            {
                if (CreateIncrementalException is not null)
                {
                    throw CreateIncrementalException;
                }

                result = CreateIncrementalResult;
                return CreateIncrementalReturnCode;
            }
        }

        private readonly AdvancedArchiveService _sut;
        public AdvancedArchiveServiceTests()
        {
            _sut = new AdvancedArchiveService();
        }

        /// <summary>
        /// Verifies that calling InitializeParallelOperations twice on the same instance is idempotent.
        /// The second call should return true if the first call succeeded.
        /// </summary>
        [Fact]
        public void InitializeParallelOperations_CalledTwice_ReturnsConsistentResult()
        {
            // Arrange & Act
            var firstResult = _sut.InitializeParallelOperations();
            var secondResult = _sut.InitializeParallelOperations();
            // Assert
            if (firstResult)
            {
                secondResult.Should().BeTrue("subsequent calls should return true when already initialized");
            }
            else
            {
                secondResult.Should().BeFalse("subsequent calls should return same failure state");
            }
        }

        public void Dispose()
        {
            _sut?.Dispose();
            GC.SuppressFinalize(this);
        }

#region VerifyArchiveAsync Tests
        /// <summary>
        /// Verifies that VerifyArchiveAsync throws ArgumentNullException when archivePath is null.
        /// Tests null parameter validation.
        /// Expected: ArgumentNullException is thrown.
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_NullArchivePath_ThrowsArgumentNullException()
        {
            // Arrange
            string? archivePath = null;
            // Act
            Func<Task> act = async () => await _sut.VerifyArchiveAsync(archivePath!);
            // Assert
            // NOTE: The actual behavior depends on native implementation.
            // This test documents expected behavior but may need adjustment based on actual runtime behavior.
            await act.Should().ThrowAsync<ArgumentNullException>().WithMessage("*archivePath*");
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync can be invoked with an empty string path.
        /// Tests edge case for empty string parameter.
        /// Expected: Returns a result (actual behavior depends on native/managed implementation).
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_EmptyArchivePath_ReturnsResult()
        {
            // Arrange
            var archivePath = string.Empty;
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath);
            // Assert
            // NOTE: Cannot verify specific behavior due to unmockable static native method.
            // The method will either fail in native code or fall back to managed implementation.
            result.Should().NotBeNull();
            result.Success.Should().BeFalse();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync can be invoked with a whitespace-only path.
        /// Tests edge case for whitespace string parameter.
        /// Expected: Returns a result (actual behavior depends on native/managed implementation).
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_WhitespaceArchivePath_ReturnsResult()
        {
            // Arrange
            var archivePath = "   ";
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath);
            // Assert
            // NOTE: Cannot verify specific behavior due to unmockable static native method.
            result.Should().NotBeNull();
            result.Success.Should().BeFalse();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync handles a non-existent file path.
        /// Tests behavior with invalid file path.
        /// Expected: Returns a result indicating failure.
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_NonExistentFile_ReturnsFailureResult()
        {
            // Arrange
            var archivePath = Path.Combine(Path.GetTempPath(), $"nonexistent_{Guid.NewGuid()}.wizz.zst");
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath);
            // Assert
            result.Should().NotBeNull();
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().NotBeNullOrEmpty();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync handles paths with special characters.
        /// Tests edge case for paths with special characters.
        /// Expected: Returns a result.
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_PathWithSpecialCharacters_ReturnsResult()
        {
            // Arrange
            var archivePath = "C:\\Test\\archive<>|?.wizz.zst";
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath);
            // Assert
            result.Should().NotBeNull();
            result.Success.Should().BeFalse();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync accepts VerificationLevel.Quick.
        /// Tests all enum values - Quick level.
        /// Expected: Method executes successfully with Quick verification level.
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_QuickVerificationLevel_ReturnsResult()
        {
            // Arrange
            var archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath, VerificationLevel.Quick);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync accepts VerificationLevel.Standard (default).
        /// Tests all enum values - Standard level.
        /// Expected: Method executes successfully with Standard verification level.
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_StandardVerificationLevel_ReturnsResult()
        {
            // Arrange
            var archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath, VerificationLevel.Standard);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync accepts VerificationLevel.Full.
        /// Tests all enum values - Full level.
        /// Expected: Method executes successfully with Full verification level.
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_FullVerificationLevel_ReturnsResult()
        {
            // Arrange
            var archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath, VerificationLevel.Full);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync accepts VerificationLevel.Checksum.
        /// Tests all enum values - Checksum level.
        /// Expected: Method executes successfully with Checksum verification level.
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_ChecksumVerificationLevel_ReturnsResult()
        {
            // Arrange
            var archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath, VerificationLevel.Checksum);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync handles out-of-range enum values.
        /// Tests edge case for invalid enum value (cast from integer).
        /// Expected: Method accepts the value (no compile-time validation for enum casting).
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_OutOfRangeVerificationLevel_ReturnsResult()
        {
            // Arrange
            var archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");
            var invalidLevel = (VerificationLevel)999;
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath, invalidLevel);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync uses default VerificationLevel.Standard when not specified.
        /// Tests default parameter value behavior.
        /// Expected: Method executes with default Standard verification level.
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_NoLevelSpecified_UsesDefaultStandard()
        {
            // Arrange
            var archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync handles very long file paths.
        /// Tests edge case for extremely long path strings.
        /// Expected: Returns a result (behavior depends on OS and filesystem limits).
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_VeryLongPath_ReturnsResult()
        {
            // Arrange
            var longPath = new string ('a', 1000) + ".wizz.zst";
            // Act
            var result = await _sut.VerifyArchiveAsync(longPath);
            // Assert
            result.Should().NotBeNull();
            result.Success.Should().BeFalse();
        }

        /// <summary>
        /// Verifies that VerifyArchiveAsync returns ArchiveVerifyResult with all expected properties.
        /// Tests the structure and properties of the returned result object.
        /// Expected: Result object has all required properties initialized.
        /// </summary>
        [Fact]
        public async Task VerifyArchiveAsync_AnyPath_ReturnsCompleteArchiveVerifyResult()
        {
            // Arrange
            var archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");
            // Act
            var result = await _sut.VerifyArchiveAsync(archivePath);
            // Assert
            result.Should().NotBeNull();
            result.TotalFiles.Should().BeGreaterThanOrEqualTo(0);
            result.VerifiedOK.Should().BeGreaterThanOrEqualTo(0);
            result.Missing.Should().BeGreaterThanOrEqualTo(0);
            result.Corrupted.Should().BeGreaterThanOrEqualTo(0);
            result.SizeMismatch.Should().BeGreaterThanOrEqualTo(0);
            result.ChecksumMismatch.Should().BeGreaterThanOrEqualTo(0);
            result.ArchiveSize.Should().BeGreaterThanOrEqualTo(0);
            result.UncompressedSize.Should().BeGreaterThanOrEqualTo(0);
            result.CompressionRatio.Should().BeGreaterThanOrEqualTo(0);
            result.VerificationTimeMs.Should().BeGreaterThanOrEqualTo(0);
        }

#endregion
#region Integration Notes
        [Fact]
        public async Task TestExtractionAsync_ValidArchivePath_UsesNativeResultWhenSuccessful()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                TestExtractionReturnCode = 1,
                TestExtractionResult = new NativeAdvancedFeatures.ExportedVerifyResult
                {
                    Success = 1,
                    TotalFiles = 3,
                    VerifiedOK = 3,
                    Corrupted = 0,
                    ErrorMessage = string.Empty
                }
            };

            // Act
            var result = await service.TestExtractionAsync("archive.wizz.zst");

            // Assert
            result.Success.Should().BeTrue();
            result.TotalFiles.Should().Be(3);
            result.VerifiedOK.Should().Be(3);
            result.ErrorMessage.Should().BeEmpty();
            service.LastTestExtractionArchivePath.Should().Be("archive.wizz.zst");
        }

        [Fact]
        public async Task TestExtractionAsync_NullPassword_PassesNullToNativeLayer()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                TestExtractionReturnCode = 1,
                TestExtractionResult = new NativeAdvancedFeatures.ExportedVerifyResult
                {
                    Success = 1,
                    ErrorMessage = string.Empty
                }
            };

            // Act
            var result = await service.TestExtractionAsync("archive.wizz.zst", password: null);

            // Assert
            result.Success.Should().BeTrue();
            service.LastTestExtractionPassword.Should().BeNull();
        }

        [Fact]
        public async Task TestExtractionAsync_WithPassword_PassesPasswordToNativeLayer()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                TestExtractionReturnCode = 1,
                TestExtractionResult = new NativeAdvancedFeatures.ExportedVerifyResult
                {
                    Success = 1,
                    ErrorMessage = string.Empty
                }
            };

            // Act
            var result = await service.TestExtractionAsync("archive.wizz.zst", "Secret#2026");

            // Assert
            result.Success.Should().BeTrue();
            service.LastTestExtractionPassword.Should().Be("Secret#2026");
        }

        [Theory]
        [InlineData("")]
        [InlineData("   ")]
        public async Task TestExtractionAsync_EmptyOrWhitespaceArchivePath_ReturnsValidationFailure(string archivePath)
        {
            // Arrange
            var service = new TestableAdvancedArchiveService();

            // Act
            var result = await service.TestExtractionAsync(archivePath);

            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Archive path is empty");
        }

        [Fact]
        public async Task TestExtractionAsync_NativeReturnsTransferError_PropagatesErrorMessage()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                TestExtractionReturnCode = 1,
                TestExtractionResult = new NativeAdvancedFeatures.ExportedVerifyResult
                {
                    Success = 0,
                    Corrupted = 1,
                    ErrorMessage = "transfer stream aborted at chunk 42"
                }
            };

            // Act
            var result = await service.TestExtractionAsync("archive.wizz.zst");

            // Assert
            result.Success.Should().BeFalse();
            result.Corrupted.Should().Be(1);
            result.ErrorMessage.Should().Be("transfer stream aborted at chunk 42");
        }

        [Fact]
        public async Task TestExtractionAsync_NativeReturnsZstdError_FallsBackToManagedVerification()
        {
            // Arrange
            var tempFile = Path.Combine(Path.GetTempPath(), $"{Guid.NewGuid()}.wizz.zst");
            await File.WriteAllBytesAsync(tempFile, [0x01, 0x02, 0x03, 0x04]);

            try
            {
                var service = new TestableAdvancedArchiveService
                {
                    TestExtractionReturnCode = 1,
                    TestExtractionResult = new NativeAdvancedFeatures.ExportedVerifyResult
                    {
                        Success = 0,
                        ErrorMessage = "zstd magic mismatch"
                    }
                };

                // Act
                var result = await service.TestExtractionAsync(tempFile);

                // Assert
                result.Success.Should().BeTrue();
                result.VerifiedOK.Should().Be(1);
                result.ErrorMessage.Should().BeNull();
            }
            finally
            {
                if (File.Exists(tempFile))
                {
                    File.Delete(tempFile);
                }
            }
        }

        [Fact]
        public async Task TestExtractionAsync_NativeThrowsException_FallsBackToManagedVerification()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                TestExtractionException = new InvalidOperationException("native crash")
            };

            // Act
            var result = await service.TestExtractionAsync("C:\\missing\\archive.wizz.zst");

            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Contain("Archive file not found");
        }

#endregion
#region CreateManifestAsync Tests
        [Fact]
        public async Task CreateManifestAsync_WithNullSourcePath_ReturnsFalse()
        {
            // Arrange
            string? sourcePath = null;

            // Act
            var result = await _sut.CreateManifestAsync(sourcePath!, "TestProfile", @"C:\Output\manifest.dat");

            // Assert
            result.Should().BeFalse();
        }

        [Fact]
        public async Task CreateManifestAsync_WithNullProfileName_ReturnsFalse()
        {
            // Arrange
            string? profileName = null;

            // Act
            var result = await _sut.CreateManifestAsync(@"C:\TestSource", profileName!, @"C:\Output\manifest.dat");

            // Assert
            result.Should().BeFalse();
        }

        [Fact]
        public async Task CreateManifestAsync_WithNullOutputPath_ReturnsFalse()
        {
            // Arrange
            string? outputPath = null;

            // Act
            var result = await _sut.CreateManifestAsync(@"C:\TestSource", "TestProfile", outputPath!);

            // Assert
            result.Should().BeFalse();
        }

        [Theory]
        [InlineData("", "TestProfile", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "TestProfile", "")]
        [InlineData("   ", "TestProfile", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "   ", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "TestProfile", "   ")]
        public async Task CreateManifestAsync_WithEmptyOrWhitespaceParameters_ReturnsFalse(string sourcePath, string profileName, string outputPath)
        {
            // Arrange
            var service = new TestableAdvancedArchiveService { CreateManifestReturnCode = 1 };

            // Act
            var result = await service.CreateManifestAsync(sourcePath, profileName, outputPath);

            // Assert
            result.Should().BeFalse();
            service.LastManifestSourcePath.Should().BeNull();
            service.LastManifestProfileName.Should().BeNull();
            service.LastManifestOutputPath.Should().BeNull();
        }

        [Fact]
        public async Task CreateManifestAsync_WithValidParameters_ReturnsNativeBooleanMapping()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService { CreateManifestReturnCode = 1 };

            // Act
            var result = await service.CreateManifestAsync(@"C:\TestSource", "ProfileA", @"C:\Output\manifest.dat");

            // Assert
            result.Should().BeTrue();
            service.LastManifestSourcePath.Should().Be(@"C:\TestSource");
            service.LastManifestProfileName.Should().Be("ProfileA");
            service.LastManifestOutputPath.Should().Be(@"C:\Output\manifest.dat");
        }

        [Fact]
        public async Task CreateManifestAsync_WhenNativeThrows_ReturnsFalse()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                CreateManifestException = new InvalidOperationException("native manifest creation failed")
            };

            // Act
            var result = await service.CreateManifestAsync(@"C:\TestSource", "ProfileA", @"C:\Output\manifest.dat");

            // Assert
            result.Should().BeFalse();
        }

        [Theory]
        [InlineData(@"C:\Invalid<Path>", "TestProfile", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "Profile!@#$%", @"C:\Invalid|Path")]
        [InlineData(@"C:\TestSource", "Profile\\nWith\\nNewlines", @"C:\Output\manifest.dat")]
        public async Task CreateManifestAsync_WithSpecialOrInvalidCharacters_ForwardsParametersToNative(string sourcePath, string profileName, string outputPath)
        {
            // Arrange
            var service = new TestableAdvancedArchiveService { CreateManifestReturnCode = 1 };

            // Act
            var result = await service.CreateManifestAsync(sourcePath, profileName, outputPath);

            // Assert
            result.Should().BeTrue();
            service.LastManifestSourcePath.Should().Be(sourcePath);
            service.LastManifestProfileName.Should().Be(profileName);
            service.LastManifestOutputPath.Should().Be(outputPath);
        }

        [Fact]
        public async Task CreateManifestAsync_WithVeryLongStrings_ForwardsParametersToNative()
        {
            // Arrange
            var longPath = new string('A', 1024);
            var longProfileName = new string('B', 512);
            var service = new TestableAdvancedArchiveService { CreateManifestReturnCode = 1 };

            // Act
            var result = await service.CreateManifestAsync(longPath, longProfileName, longPath);

            // Assert
            result.Should().BeTrue();
            service.LastManifestSourcePath.Should().Be(longPath);
            service.LastManifestProfileName.Should().Be(longProfileName);
            service.LastManifestOutputPath.Should().Be(longPath);
        }

        /// <summary>
        /// Tests that CreateManifestAsync correctly converts native return value to boolean.
        /// 
        /// LIMITATION: Cannot test boolean conversion logic without mocking ability.
        /// The method converts (native_result != 0) to bool, where:
        /// - 0 should return false
        /// - Non-zero should return true
        /// 
        /// This conversion cannot be verified without controlling the native return value.
        /// </summary>
        [Fact]
        public async Task CreateManifestAsync_ConvertsNativeReturnValueToBoolean_CannotTestWithoutMocking()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService { CreateManifestReturnCode = 1 };

            // Act
            var success = await service.CreateManifestAsync(@"C:\Source", "ProfileA", @"C:\Out\manifest.json");
            service.CreateManifestReturnCode = 0;
            var failure = await service.CreateManifestAsync(@"C:\Source", "ProfileA", @"C:\Out\manifest.json");

            // Assert
            success.Should().BeTrue();
            failure.Should().BeFalse();
        }

#endregion
#region CompareWithManifestAsync Tests
        /// <summary>
        /// Tests that CompareWithManifestAsync returns null when provided with an empty source path.
        /// The native function is expected to fail with invalid input, resulting in a null return value.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithEmptySourcePath_ReturnsNull()
        {
            // Arrange
            var sourcePath = string.Empty;
            var manifestPath = @"C:\Temp\manifest.json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with empty source path");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync returns null when provided with an empty manifest path.
        /// The native function is expected to fail with invalid input, resulting in a null return value.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithEmptyManifestPath_ReturnsNull()
        {
            // Arrange
            var sourcePath = @"C:\Temp\Source";
            var manifestPath = string.Empty;
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with empty manifest path");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync returns null when provided with a whitespace-only source path.
        /// The native function is expected to fail with invalid input, resulting in a null return value.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithWhitespaceSourcePath_ReturnsNull()
        {
            // Arrange
            var sourcePath = "   ";
            var manifestPath = @"C:\Temp\manifest.json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with whitespace-only source path");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync returns null when provided with a whitespace-only manifest path.
        /// The native function is expected to fail with invalid input, resulting in a null return value.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithWhitespaceManifestPath_ReturnsNull()
        {
            // Arrange
            var sourcePath = @"C:\Temp\Source";
            var manifestPath = "   ";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with whitespace-only manifest path");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync returns null when provided with an invalid character in source path.
        /// The native function is expected to fail with invalid input, resulting in a null return value.
        /// </summary>
        [Theory]
        [InlineData("C:\\Temp\\Source|Invalid")]
        [InlineData("C:\\Temp\\Source<Invalid")]
        [InlineData("C:\\Temp\\Source>Invalid")]
        [InlineData("C:\\Temp\\Source\"Invalid")]
        [InlineData("C:\\Temp\\Source*Invalid")]
        [InlineData("C:\\Temp\\Source?Invalid")]
        public async Task CompareWithManifestAsync_WithInvalidCharactersInSourcePath_ReturnsNull(string sourcePath)
        {
            // Arrange
            var manifestPath = @"C:\Temp\manifest.json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with invalid characters in source path");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync returns null when provided with an invalid character in manifest path.
        /// The native function is expected to fail with invalid input, resulting in a null return value.
        /// </summary>
        [Theory]
        [InlineData("C:\\Temp\\manifest|Invalid.json")]
        [InlineData("C:\\Temp\\manifest<Invalid.json")]
        [InlineData("C:\\Temp\\manifest>Invalid.json")]
        [InlineData("C:\\Temp\\manifest\"Invalid.json")]
        [InlineData("C:\\Temp\\manifest*Invalid.json")]
        [InlineData("C:\\Temp\\manifest?Invalid.json")]
        public async Task CompareWithManifestAsync_WithInvalidCharactersInManifestPath_ReturnsNull(string manifestPath)
        {
            // Arrange
            var sourcePath = @"C:\Temp\Source";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with invalid characters in manifest path");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync returns null when provided with a non-existent source path.
        /// The native function is expected to fail when the source path does not exist, resulting in a null return value.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithNonExistentSourcePath_ReturnsNull()
        {
            // Arrange
            var sourcePath = @"C:\NonExistent\Path\That\Does@Not\Exist\Source";
            var manifestPath = @"C:\Temp\manifest.json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with non-existent source path");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync returns null when provided with a non-existent manifest path.
        /// The native function is expected to fail when the manifest file does not exist, resulting in a null return value.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithNonExistentManifestPath_ReturnsNull()
        {
            // Arrange
            var sourcePath = @"C:\Temp\Source";
            var manifestPath = @"C:\NonExistent\Path\That\Does\Not\Exist\manifest.json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with non-existent manifest path");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync returns null when both paths are empty.
        /// The native function is expected to fail with invalid input, resulting in a null return value.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithBothPathsEmpty_ReturnsNull()
        {
            // Arrange
            var sourcePath = string.Empty;
            var manifestPath = string.Empty;
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with both paths empty");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync handles very long path strings.
        /// Paths exceeding MAX_PATH (260 characters on Windows) may cause the native function to fail.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithVeryLongSourcePath_ReturnsNull()
        {
            // Arrange
            var sourcePath = @"C:\Temp\" + new string ('a', 300);
            var manifestPath = @"C:\Temp\manifest.json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with excessively long source path");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync handles very long manifest path strings.
        /// Paths exceeding MAX_PATH (260 characters on Windows) may cause the native function to fail.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithVeryLongManifestPath_ReturnsNull()
        {
            // Arrange
            var sourcePath = @"C:\Temp\Source";
            var manifestPath = @"C:\Temp\" + new string ('b', 300) + ".json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            result.Should().BeNull("native function should fail with excessively long manifest path");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync handles paths with special characters.
        /// Tests various special but valid characters in file paths.
        /// </summary>
        [Theory]
        [InlineData(@"C:\Temp\Source With Spaces")]
        [InlineData(@"C:\Temp\Source-With-Dashes")]
        [InlineData(@"C:\Temp\Source_With_Underscores")]
        [InlineData(@"C:\Temp\Source.With.Dots")]
        [InlineData(@"C:\Temp\Source(With)Parentheses")]
        [InlineData(@"C:\Temp\Source[With]Brackets")]
        public async Task CompareWithManifestAsync_WithSpecialCharactersInSourcePath_HandlesGracefully(string sourcePath)
        {
            // Arrange
            var manifestPath = @"C:\Temp\manifest.json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            // Result may be null if path doesn't exist or native function fails,
            // but the method should not throw an exception
            result.Should().BeNull("path with special characters likely does not exist");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync handles relative paths.
        /// The native function may or may not support relative paths.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithRelativeSourcePath_HandlesGracefully()
        {
            // Arrange
            var sourcePath = @".\Source";
            var manifestPath = @"C:\Temp\manifest.json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            // Result may be null depending on native implementation support for relative paths
            result.Should().BeNull("relative path handling depends on native implementation");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync handles relative manifest path.
        /// The native function may or may not support relative paths.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithRelativeManifestPath_HandlesGracefully()
        {
            // Arrange
            var sourcePath = @"C:\Temp\Source";
            var manifestPath = @".\manifest.json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            // Result may be null depending on native implementation support for relative paths
            result.Should().BeNull("relative path handling depends on native implementation");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync handles UNC paths.
        /// UNC paths may or may not be supported by the native function.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_WithUNCPath_HandlesGracefully()
        {
            // Arrange
            var sourcePath = @"\\server\share\folder";
            var manifestPath = @"C:\Temp\manifest.json";
            // Act
            var result = await _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            // Assert
            // Result may be null if UNC path is not accessible or not supported
            result.Should().BeNull("UNC path handling depends on network availability and native implementation");
        }

        /// <summary>
        /// Tests that CompareWithManifestAsync properly awaits and returns asynchronously.
        /// Verifies the async behavior completes without blocking.
        /// </summary>
        [Fact]
        public async Task CompareWithManifestAsync_CompletesAsynchronously()
        {
            // Arrange
            var sourcePath = @"C:\Temp\Source";
            var manifestPath = @"C:\Temp\manifest.json";
            // Act
            var task = _sut.CompareWithManifestAsync(sourcePath, manifestPath);
            var result = await task;
            // Assert
            task.IsCompleted.Should().BeTrue("task should complete");
        }

#endregion
#region CreateIncrementalBackupAsync Tests
        /// <summary>
        /// Tests that CreateIncrementalBackupAsync returns a failed result when the native call fails (returns 0).
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: When NativeAdvancedFeatures.IncrementalBackup_CreateIncremental returns 0,
        /// the method should return an IncrementalBackupResult with Success=false and ErrorMessage="Failed to create incremental backup".
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenNativeCallFails_ReturnsFailedResult()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                CreateIncrementalReturnCode = 0,
                CreateIncrementalResult = new NativeAdvancedFeatures.ExportedIncrementalResult
                {
                    Success = 0,
                    BackupId = string.Empty,
                    ArchivePath = string.Empty,
                    ErrorMessage = string.Empty
                }
            };

            // Act
            var result = await service.CreateIncrementalBackupAsync(@"C:\Source", @"C:\Destination", @"C:\Manifest.json");

            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Failed to create incremental backup");
            result.BackupId.Should().BeEmpty();
            result.ArchivePath.Should().BeEmpty();
            result.FilesAdded.Should().Be(0);
            result.FilesModified.Should().Be(0);
            result.FilesUnchanged.Should().Be(0);
            result.TotalBytes.Should().Be(0);
            result.DeltaBytes.Should().Be(0);
            result.ArchiveBytes.Should().Be(0);
            result.SpaceSavingsPercent.Should().Be(0);
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync returns a successful result when the native call succeeds (returns non-zero).
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: When NativeAdvancedFeatures.IncrementalBackup_CreateIncremental returns non-zero,
        /// the method should return an IncrementalBackupResult with data from the native ExportedIncrementalResult struct.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenNativeCallSucceeds_ReturnsSuccessResult()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                CreateIncrementalReturnCode = 1,
                CreateIncrementalResult = new NativeAdvancedFeatures.ExportedIncrementalResult
                {
                    Success = 1,
                    BackupId = "BKP-001",
                    ArchivePath = @"C:\Backups\bkp.wizz.zst",
                    FilesAdded = 2,
                    FilesModified = 3,
                    FilesUnchanged = 4,
                    TotalBytes = 100,
                    DeltaBytes = 50,
                    ArchiveBytes = 40,
                    SpaceSavingsPercent = 60,
                    ErrorMessage = string.Empty
                }
            };

            // Act
            var result = await service.CreateIncrementalBackupAsync(@"C:\Source", @"C:\Destination", @"C:\Manifest.json");

            // Assert
            result.Success.Should().BeTrue();
            result.BackupId.Should().Be("BKP-001");
            result.ArchivePath.Should().Be(@"C:\Backups\bkp.wizz.zst");
            result.FilesAdded.Should().Be(2);
            result.FilesModified.Should().Be(3);
            result.FilesUnchanged.Should().Be(4);
            result.TotalBytes.Should().Be(100);
            result.DeltaBytes.Should().Be(50);
            result.ArchiveBytes.Should().Be(40);
            result.SpaceSavingsPercent.Should().Be(60);
            result.ErrorMessage.Should().BeEmpty();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync correctly interprets Success field from native result.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: The Success property should be true when native result.Success != 0, false otherwise.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenNativeSuccessIsZero_ReturnsSuccessFalse()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                CreateIncrementalReturnCode = 1,
                CreateIncrementalResult = new NativeAdvancedFeatures.ExportedIncrementalResult
                {
                    Success = 0,
                    BackupId = "BKP-ERR",
                    ArchivePath = @"C:\Backups\bkp.wizz.zst",
                    ErrorMessage = "Native operation failed"
                }
            };

            // Act
            var result = await service.CreateIncrementalBackupAsync(@"C:\Source", @"C:\Destination", @"C:\Manifest.json");

            // Assert
            result.Success.Should().BeFalse();
            result.BackupId.Should().Be("BKP-ERR");
            result.ErrorMessage.Should().Be("Native operation failed");
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles null sourcePath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should throw ArgumentNullException or return a failed result.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenSourcePathIsNull_ThrowsOrFails()
        {
            // Arrange
            string? sourcePath = null;
            var destPath = @"C:\Dest";
            var manifestPath = @"C:\Manifest.json";

            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath!, destPath, manifestPath);

            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Source path is required");
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles empty sourcePath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should return a failed result.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenSourcePathIsEmpty_ReturnsFailedResult()
        {
            // Arrange
            var sourcePath = string.Empty;
            var destPath = @"C:\Dest";
            var manifestPath = @"C:\Manifest.json";
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Source path is required");
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles whitespace-only sourcePath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should return a failed result.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenSourcePathIsWhitespace_ReturnsFailedResult()
        {
            // Arrange
            var sourcePath = "   ";
            var destPath = @"C:\Dest";
            var manifestPath = @"C:\Manifest.json";
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Source path is required");
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles null destPath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should throw ArgumentNullException or return a failed result.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenDestPathIsNull_ThrowsOrFails()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            string? destPath = null;
            var manifestPath = @"C:\Manifest.json";

            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath!, manifestPath);

            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Destination path is required");
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles empty destPath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should return a failed result.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenDestPathIsEmpty_ReturnsFailedResult()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = string.Empty;
            var manifestPath = @"C:\Manifest.json";
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Destination path is required");
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles null previousManifestPath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should throw ArgumentNullException or return a failed result.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenPreviousManifestPathIsNull_ThrowsOrFails()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            string? manifestPath = null;

            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath!);

            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Previous manifest path is required");
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles empty previousManifestPath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should return a failed result.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenPreviousManifestPathIsEmpty_ReturnsFailedResult()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            var manifestPath = string.Empty;
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Previous manifest path is required");
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles invalid path characters in sourcePath.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should return a failed result.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenSourcePathHasInvalidCharacters_ReturnsFailedResult()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                CreateIncrementalReturnCode = 1,
                CreateIncrementalResult = new NativeAdvancedFeatures.ExportedIncrementalResult
                {
                    Success = 0,
                    ErrorMessage = "Invalid source path"
                }
            };

            // Act
            var result = await service.CreateIncrementalBackupAsync(@"C:\Source\<>|?*", @"C:\Destination", @"C:\Manifest.json");

            // Assert
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Invalid source path");
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles very long path strings.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should handle paths within Windows limits or return a failed result.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenPathsAreVeryLong_HandlesGracefully()
        {
            // Arrange
            var sourcePath = @"C:\" + new string('a', 500);
            var destPath = @"C:\" + new string('b', 500);
            var manifestPath = @"C:\" + new string('c', 500);
            var service = new TestableAdvancedArchiveService
            {
                CreateIncrementalReturnCode = 0,
                CreateIncrementalResult = new NativeAdvancedFeatures.ExportedIncrementalResult()
            };

            // Act
            var result = await service.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);

            // Assert
            result.Should().NotBeNull();
            result.Success.Should().BeFalse();
            result.ErrorMessage.Should().Be("Failed to create incremental backup");
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync correctly maps all fields from native result.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: All fields from ExportedIncrementalResult should be correctly mapped to IncrementalBackupResult.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_WhenNativeCallSucceeds_MapsAllFieldsCorrectly()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                CreateIncrementalReturnCode = 1,
                CreateIncrementalResult = new NativeAdvancedFeatures.ExportedIncrementalResult
                {
                    Success = 1,
                    BackupId = "BKP-001",
                    ArchivePath = @"C:\Backups\bkp.wizz.zst",
                    FilesAdded = 2,
                    FilesModified = 3,
                    FilesUnchanged = 4,
                    TotalBytes = 100,
                    DeltaBytes = 50,
                    ArchiveBytes = 40,
                    SpaceSavingsPercent = 60,
                    ErrorMessage = string.Empty
                }
            };

            // Act
            var result = await service.CreateIncrementalBackupAsync(@"C:\Source", @"C:\Destination", @"C:\Manifest.json");

            // Assert
            result.Success.Should().BeTrue();
            result.BackupId.Should().Be("BKP-001");
            result.ArchivePath.Should().Be(@"C:\Backups\bkp.wizz.zst");
            result.FilesAdded.Should().Be(2);
            result.FilesModified.Should().Be(3);
            result.FilesUnchanged.Should().Be(4);
            result.TotalBytes.Should().Be(100);
            result.DeltaBytes.Should().Be(50);
            result.ArchiveBytes.Should().Be(40);
            result.SpaceSavingsPercent.Should().Be(60);
            result.ErrorMessage.Should().BeEmpty();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync executes asynchronously.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: The method should return a Task that can be awaited.
        /// </summary>
        [Fact]
        public async Task CreateIncrementalBackupAsync_ExecutesAsynchronously_ReturnsTask()
        {
            // Arrange
            var service = new TestableAdvancedArchiveService
            {
                CreateIncrementalReturnCode = 0,
                CreateIncrementalResult = new NativeAdvancedFeatures.ExportedIncrementalResult()
            };

            // Act
            var task = service.CreateIncrementalBackupAsync(@"C:\Source", @"C:\Destination", @"C:\Manifest.json");

            // Assert
            task.Should().NotBeNull();
            task.Should().BeAssignableTo<Task<IncrementalBackupResult>>();
            var result = await task;
            result.Should().NotBeNull();
        }

#endregion
#region ScanForConflictsAsync Tests
        /// <summary>
        /// Verifies that ScanForConflictsAsync returns a non-null ConflictSummary when called with valid paths.
        /// The method should never return null, even if the native scan fails.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WithValidPaths_ReturnsNonNullConflictSummary()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync returns an empty ConflictSummary with default values
        /// when the native scan is unavailable or fails.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WhenNativeScanUnavailable_ReturnsEmptyConflictSummary()
        {
            // Arrange
            var sourcePath = @"C:\NonExistentSource";
            var destPath = @"C:\NonExistentDest";
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath);
            // Assert
            result.Should().NotBeNull();
            result.Conflicts.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync does not throw exceptions when called with null source path.
        /// The method should handle exceptions internally and return an empty ConflictSummary.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WithNullSourcePath_ReturnsEmptyConflictSummary()
        {
            // Arrange
            string? sourcePath = null;
            var destPath = @"C:\Destination";
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath!, destPath);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync does not throw exceptions when called with null destination path.
        /// The method should handle exceptions internally and return an empty ConflictSummary.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WithNullDestPath_ReturnsEmptyConflictSummary()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            string? destPath = null;
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath!);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync does not throw exceptions when called with empty source path.
        /// The method should handle exceptions internally and return an empty ConflictSummary.
        /// </summary>
        [Theory]
        [InlineData("")]
        [InlineData("   ")]
        public async Task ScanForConflictsAsync_WithEmptyOrWhitespaceSourcePath_ReturnsEmptyConflictSummary(string sourcePath)
        {
            // Arrange
            var destPath = @"C:\Destination";
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync does not throw exceptions when called with empty destination path.
        /// The method should handle exceptions internally and return an empty ConflictSummary.
        /// </summary>
        [Theory]
        [InlineData("")]
        [InlineData("   ")]
        public async Task ScanForConflictsAsync_WithEmptyOrWhitespaceDestPath_ReturnsEmptyConflictSummary(string destPath)
        {
            // Arrange
            var sourcePath = @"C:\Source";
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync handles invalid path characters gracefully.
        /// The method should handle exceptions internally and return an empty ConflictSummary.
        /// </summary>
        [Theory]
        [InlineData("C:\\Temp\\Source|Invalid")]
        [InlineData("C:\\Temp\\Source<Invalid")]
        [InlineData("C:\\Temp\\Source>Invalid")]
        [InlineData("C:\\Temp\\Source\"Invalid")]
        [InlineData("C:\\Temp\\Source*Invalid")]
        [InlineData("C:\\Temp\\Source?Invalid")]
        public async Task ScanForConflictsAsync_WithInvalidPathCharacters_ReturnsEmptyConflictSummary(string invalidPath)
        {
            // Arrange
            var destPath = @"C:\Destination";
            // Act
            var result = await _sut.ScanForConflictsAsync(invalidPath, destPath);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync handles very long paths without throwing exceptions.
        /// The method should handle exceptions internally and return an empty ConflictSummary.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WithVeryLongPath_ReturnsEmptyConflictSummary()
        {
            // Arrange
            var veryLongPath = @"C:\" + new string ('a', 1000);
            var destPath = @"C:\Destination";
            // Act
            var result = await _sut.ScanForConflictsAsync(veryLongPath, destPath);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync handles zero maxConflicts parameter.
        /// The method should handle this edge case and return an empty ConflictSummary.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WithZeroMaxConflicts_ReturnsEmptyConflictSummary()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            var maxConflicts = 0;
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath, maxConflicts);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync handles negative maxConflicts parameter.
        /// The method should handle this edge case and return an empty ConflictSummary.
        /// </summary>
        [Theory]
        [InlineData(-1)]
        [InlineData(-100)]
        [InlineData(int.MinValue)]
        public async Task ScanForConflictsAsync_WithNegativeMaxConflicts_ReturnsEmptyConflictSummary(int maxConflicts)
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath, maxConflicts);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync handles very large maxConflicts parameter.
        /// The method should handle this edge case without throwing OutOfMemoryException.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WithVeryLargeMaxConflicts_ReturnsEmptyConflictSummary()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            var maxConflicts = int.MaxValue;
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath, maxConflicts);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync uses the default maxConflicts value when not specified.
        /// Tests default parameter value behavior.
        /// Expected: Method executes with default Standard verification level.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WithoutMaxConflictsParameter_UsesDefaultValue()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath);
            // Assert
            result.Should().NotBeNull();
            result.Conflicts.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync handles very large source and destination paths.
        /// This tests the limits of path length and buffer sizes in the native implementation.
        /// Expected: Should return a result indicating success or failure without crashing.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WithVeryLargeSourceAndDestinationPaths_ReturnsEmptyConflictSummary()
        {
            // Arrange
            var sourcePath = @"C:\" + new string('a', 500);
            var destPath = @"C:\" + new string ('b', 500);
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync initializes the ConflictSummary fields correctly.
        /// All numeric fields should be set to zero when no conflicts are found.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WhenNoConflictsFound_InitializesFieldsToZero()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.FileConflicts.Should().Be(0);
            result.DirectoryConflicts.Should().Be(0);
            result.PermissionConflicts.Should().Be(0);
            result.TotalSourceBytes.Should().Be(0);
            result.TotalDestBytes.Should().Be(0);
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync can be called multiple times with different parameters.
        /// This tests the ability to queue multiple scans without interference.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_ConcurrentCalls_WithDifferentParameters_AllComplete()
        {
            // Arrange
            var sourcePath1 = @"C:\Source1";
            var destPath1 = @"C:\Destination1";
            var sourcePath2 = @"C:\Source2";
            var destPath2 = @"C:\Destination2";
            var task1 = _sut.ScanForConflictsAsync(sourcePath1, destPath1);
            var task2 = _sut.ScanForConflictsAsync(sourcePath2, destPath2);
            // Act
            await Task.WhenAll(task1, task2);
            // Assert
            // Both tasks should complete without exceptions
            task1.IsCompletedSuccessfully.Should().BeTrue();
            task2.IsCompletedSuccessfully.Should().BeTrue();
            var result1 = await task1;
            var result2 = await task2;
            result1.Should().NotBeNull();
            result2.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync can handle a mix of valid and invalid paths.
        /// Valid paths should be processed, and invalid paths should not cause exceptions.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_MixedValidAndInvalidPaths_HandlesGracefully()
        {
            // Arrange
            var validSourcePath = @"C:\Source";
            var invalidSourcePath = @"C:\InvalidPath";
            var destPath = @"C:\Destination";
            // Act
            var result1 = await _sut.ScanForConflictsAsync(validSourcePath, destPath);
            var result2 = await _sut.ScanForConflictsAsync(invalidSourcePath, destPath);
            // Assert
            result1.Should().NotBeNull();
            result1.TotalConflicts.Should().Be(0);
            result1.Conflicts.Should().BeEmpty();
            result2.Should().NotBeNull();
            result2.TotalConflicts.Should().Be(0);
            result2.Conflicts.Should().BeEmpty();
        }

#endregion
    }
}


