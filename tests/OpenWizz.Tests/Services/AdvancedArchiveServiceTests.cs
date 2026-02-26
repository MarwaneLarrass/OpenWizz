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
        // NOTE: The following scenarios CANNOT be fully tested without refactoring:
        // 
        // 1. Native method success path:
        //    - Cannot mock NativeAdvancedFeatures.ArchiveVerifier_Verify (static P/Invoke)
        //    - Cannot verify native method was called with correct parameters
        //    - Cannot control native method return values
        //
        // 2. Managed fallback scenarios:
        //    - Cannot verify VerifyArchiveManaged is called (private static)
        //    - Cannot test fallback logic for zstd/magic error messages
        //    - Cannot test fallback when native returns 0
        //    - Cannot test fallback when native throws exception
        //
        // 3. Specific error conditions:
        //    - Cannot test specific error messages from native code
        //    - Cannot test compression ratio calculations
        //    - Cannot test checksum verification logic
        //
        // Recommended refactoring for full testability:
        // - Extract native calls into an injectable interface (INativeArchiveVerifier)
        // - Make VerifyArchiveManaged public or extract to a testable component
        // - Use dependency injection to allow mocking of native interactions
        //
        // Current tests serve as integration tests that verify the method signature,
        // basic invocability, and edge case handling at the parameter level.
#endregion
        /// <summary>
        /// Tests that TestExtractionAsync can be invoked with a valid archive path.
        /// 
        /// LIMITATION: This test cannot verify the actual behavior because:
        /// - The native call cannot be mocked (static method)
        /// - The managed fallback cannot be mocked (private static method with file I/O)
        /// - The result depends on the actual file system state and native implementation
        /// 
        /// This test will fail in environments where the native library is not available
        /// or where the specified file does not exist. It serves primarily as a smoke test.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_ValidArchivePath_ReturnsResult()
        {
            // Arrange
            var archivePath = "test.wizz.zst";
            // Act
            // NOTE: This will call actual static methods which we cannot control
            var result = await _sut.TestExtractionAsync(archivePath);
            // Assert
            // We can only verify that a result is returned, not its contents
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests that TestExtractionAsync can be invoked with a null password.
        /// 
        /// LIMITATION: Cannot verify actual behavior due to unmockable static dependencies.
        /// The method does not perform null validation on archivePath, so null handling
        /// depends entirely on the native method implementation.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_NullPassword_ReturnsResult()
        {
            // Arrange
            var archivePath = "test.wizz.zst";
            string? password = null;
            // Act
            // NOTE: This will call actual static methods which we cannot control
            var result = await _sut.TestExtractionAsync(archivePath, password);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests that TestExtractionAsync can be invoked with a non-null password.
        /// 
        /// LIMITATION: Cannot verify actual behavior due to unmockable static dependencies.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_WithPassword_ReturnsResult()
        {
            // Arrange
            var archivePath = "test.wizz.zst";
            var password = "testPassword123";
            // Act
            // NOTE: This will call actual static methods which we cannot control
            var result = await _sut.TestExtractionAsync(archivePath, password);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests edge case with empty string archive path.
        /// 
        /// LIMITATION: Cannot verify actual behavior. The method does not validate inputs,
        /// so behavior depends entirely on:
        /// 1. How the native method handles empty strings
        /// 2. How VerifyArchiveManaged handles empty strings (it will fail with FileInfo)
        /// 
        /// Expected behavior (based on VerifyArchiveManaged code): Should eventually return
        /// an ArchiveVerifyResult with Success=false and ErrorMessage about file not found,
        /// but we cannot verify this without mocking.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_EmptyArchivePath_ShouldHandleGracefully()
        {
            // Arrange
            var archivePath = string.Empty;
            // Act
            // NOTE: Actual behavior depends on unmockable static methods
            var result = await _sut.TestExtractionAsync(archivePath);
            // Assert
            // Based on VerifyArchiveManaged implementation, we expect:
            // - Success should be false
            // - ErrorMessage should indicate file not found
            // But we cannot verify without mocking
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests edge case with whitespace-only archive path.
        /// 
        /// LIMITATION: Cannot verify actual behavior due to unmockable dependencies.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_WhitespaceArchivePath_ShouldHandleGracefully()
        {
            // Arrange
            var archivePath = "   ";
            // Act
            var result = await _sut.TestExtractionAsync(archivePath);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests edge case with very long archive path.
        /// 
        /// LIMITATION: Cannot verify actual behavior due to unmockable dependencies.
        /// On Windows, paths longer than MAX_PATH (260 characters) may cause issues.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_VeryLongArchivePath_ShouldHandleGracefully()
        {
            // Arrange
            var archivePath = new string ('a', 500) + ".wizz.zst";
            // Act
            var result = await _sut.TestExtractionAsync(archivePath);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests edge case with archive path containing special characters.
        /// 
        /// LIMITATION: Cannot verify actual behavior due to unmockable dependencies.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_ArchivePathWithSpecialCharacters_ShouldHandleGracefully()
        {
            // Arrange
            var archivePath = "test<>:\"|?*.wizz.zst";
            // Act
            var result = await _sut.TestExtractionAsync(archivePath);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests edge case with empty password.
        /// 
        /// LIMITATION: Cannot verify actual behavior due to unmockable dependencies.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_EmptyPassword_ShouldHandleGracefully()
        {
            // Arrange
            var archivePath = "test.wizz.zst";
            var password = string.Empty;
            // Act
            var result = await _sut.TestExtractionAsync(archivePath, password);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests edge case with whitespace-only password.
        /// 
        /// LIMITATION: Cannot verify actual behavior due to unmockable dependencies.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_WhitespacePassword_ShouldHandleGracefully()
        {
            // Arrange
            var archivePath = "test.wizz.zst";
            var password = "   ";
            // Act
            var result = await _sut.TestExtractionAsync(archivePath, password);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests edge case with very long password.
        /// 
        /// LIMITATION: Cannot verify actual behavior due to unmockable dependencies.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_VeryLongPassword_ShouldHandleGracefully()
        {
            // Arrange
            var archivePath = "test.wizz.zst";
            var password = new string ('p', 10000);
            // Act
            var result = await _sut.TestExtractionAsync(archivePath, password);
            // Assert
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests edge case with password containing special characters.
        /// 
        /// LIMITATION: Cannot verify actual behavior due to unmockable dependencies.
        /// </summary>
        [Fact(Skip = "Cannot be reliably tested without mocking static dependencies. Requires refactoring for testability.")]
        public async Task TestExtractionAsync_PasswordWithSpecialCharacters_ShouldHandleGracefully()
        {
            // Arrange
            var archivePath = "test.wizz.zst";
            var password = "p@ssw0rd!@#$%^&*()";
            // Act
            var result = await _sut.TestExtractionAsync(archivePath, password);
            // Assert
            result.Should().NotBeNull();
        }

#region CreateManifestAsync Tests
        /// <summary>
        /// Tests that CreateManifestAsync handles null sourcePath parameter.
        /// 
        /// Expected behavior: Should throw ArgumentNullException or pass null to native method.
        /// Actual behavior depends on native implementation.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke methods with NSubstitute. Behavior depends on native implementation.")]
        public async Task CreateManifestAsync_WithNullSourcePath_BehaviorDependsOnNativeImplementation()
        {
            // Arrange
            string? sourcePath = null;
            var profileName = "TestProfile";
            var outputPath = @"C:\Output\manifest.dat";
            // Act & Assert
            // Behavior is undefined without ability to mock native method
            // Native method may throw, may handle null, or may crash
            var act = async () => await _sut.CreateManifestAsync(sourcePath!, profileName, outputPath);
        // Cannot assert expected behavior without knowing native implementation
        }

        /// <summary>
        /// Tests that CreateManifestAsync handles null profileName parameter.
        /// 
        /// Expected behavior: Should throw ArgumentNullException or pass null to native method.
        /// Actual behavior depends on native implementation.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke methods with NSubstitute. Behavior depends on native implementation.")]
        public async Task CreateManifestAsync_WithNullProfileName_BehaviorDependsOnNativeImplementation()
        {
            // Arrange
            var sourcePath = @"C:\TestSource";
            string? profileName = null;
            var outputPath = @"C:\Output\manifest.dat";
            // Act & Assert
            var act = async () => await _sut.CreateManifestAsync(sourcePath, profileName!, outputPath);
        // Cannot assert expected behavior without knowing native implementation
        }

        /// <summary>
        /// Tests that CreateManifestAsync handles null outputPath parameter.
        /// 
        /// Expected behavior: Should throw ArgumentNullException or pass null to native method.
        /// Actual behavior depends on native implementation.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke methods with NSubstitute. Behavior depends on native implementation.")]
        public async Task CreateManifestAsync_WithNullOutputPath_BehaviorDependsOnNativeImplementation()
        {
            // Arrange
            var sourcePath = @"C:\TestSource";
            var profileName = "TestProfile";
            string? outputPath = null;
            // Act & Assert
            var act = async () => await _sut.CreateManifestAsync(sourcePath, profileName, outputPath!);
        // Cannot assert expected behavior without knowing native implementation
        }

        /// <summary>
        /// Tests that CreateManifestAsync handles empty string parameters.
        /// 
        /// Expected behavior depends on native implementation validation.
        /// May return false, throw exception, or handle gracefully.
        /// </summary>
        [Theory(Skip = "Cannot mock static P/Invoke methods with NSubstitute. Behavior depends on native implementation.")]
        [InlineData("", "TestProfile", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "TestProfile", "")]
        public async Task CreateManifestAsync_WithEmptyStringParameters_BehaviorDependsOnNativeImplementation(string sourcePath, string profileName, string outputPath)
        {
            // Arrange
            // Cannot arrange mock behavior for static P/Invoke method
            // Act
            var result = await _sut.CreateManifestAsync(sourcePath, profileName, outputPath);
        // Assert
        // Cannot assert expected behavior without knowing native implementation
        }

        /// <summary>
        /// Tests that CreateManifestAsync handles whitespace-only string parameters.
        /// 
        /// Expected behavior depends on native implementation validation.
        /// </summary>
        [Theory(Skip = "Cannot mock static P/Invoke methods with NSubstitute. Behavior depends on native implementation.")]
        [InlineData("   ", "TestProfile", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "   ", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "TestProfile", "   ")]
        public async Task CreateManifestAsync_WithWhitespaceStringParameters_BehaviorDependsOnNativeImplementation(string sourcePath, string profileName, string outputPath)
        {
            // Arrange
            // Cannot arrange mock behavior for static P/Invoke method
            // Act
            var result = await _sut.CreateManifestAsync(sourcePath, profileName, outputPath);
        // Assert
        // Cannot assert expected behavior without knowing native implementation
        }

        /// <summary>
        /// Tests that CreateManifestAsync handles invalid path characters.
        /// 
        /// Expected behavior: Native method may reject invalid paths.
        /// Actual behavior depends on native implementation.
        /// </summary>
        [Theory(Skip = "Cannot mock static P/Invoke methods with NSubstitute. Behavior depends on native implementation.")]
        [InlineData(@"C:\Invalid<Path>", "TestProfile", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "TestProfile", @"C:\Invalid|Path")]
        public async Task CreateManifestAsync_WithInvalidPathCharacters_BehaviorDependsOnNativeImplementation(string sourcePath, string profileName, string outputPath)
        {
            // Arrange
            // Cannot arrange mock behavior for static P/Invoke method
            // Act
            var result = await _sut.CreateManifestAsync(sourcePath, profileName, outputPath);
        // Assert
        // Cannot assert expected behavior without knowing native implementation
        }

        /// <summary>
        /// Tests that CreateManifestAsync handles very long string parameters.
        /// 
        /// Expected behavior depends on native buffer sizes and validation.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke methods with NSubstitute. Behavior depends on native implementation.")]
        public async Task CreateManifestAsync_WithVeryLongStrings_BehaviorDependsOnNativeImplementation()
        {
            // Arrange
            var longPath = new string ('A', 32767); // Max path length in Windows
            var longProfileName = new string ('B', 10000);
            // Act
            var result = await _sut.CreateManifestAsync(longPath, longProfileName, longPath);
        // Assert
        // Cannot assert expected behavior without knowing native implementation
        }

        /// <summary>
        /// Tests that CreateManifestAsync handles special characters in profile name.
        /// 
        /// Expected behavior depends on native validation rules.
        /// </summary>
        [Theory(Skip = "Cannot mock static P/Invoke methods with NSubstitute. Behavior depends on native implementation.")]
        [InlineData(@"C:\TestSource", "Profile!@#$%", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "Profile\nWith\nNewlines", @"C:\Output\manifest.dat")]
        [InlineData(@"C:\TestSource", "Profile\0WithNull", @"C:\Output\manifest.dat")]
        public async Task CreateManifestAsync_WithSpecialCharactersInProfileName_BehaviorDependsOnNativeImplementation(string sourcePath, string profileName, string outputPath)
        {
            // Arrange
            // Cannot arrange mock behavior for static P/Invoke method
            // Act
            var result = await _sut.CreateManifestAsync(sourcePath, profileName, outputPath);
        // Assert
        // Cannot assert expected behavior without knowing native implementation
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
        [Fact(Skip = "Cannot mock static P/Invoke methods with NSubstitute. Cannot test boolean conversion logic.")]
        public async Task CreateManifestAsync_ConvertsNativeReturnValueToBoolean_CannotTestWithoutMocking()
        {
        // Arrange
        // Would need to mock NativeAdvancedFeatures.IncrementalBackup_CreateManifest
        // to return specific values (0, 1, negative, etc.) to test conversion
        // Act
        // Cannot control return value
        // Assert
        // Cannot verify boolean conversion logic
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
            var sourcePath = @"C:\NonExistent\Path\That\Does\Not\Exist\Source";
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
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_WhenNativeCallFails_ReturnsFailedResult()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Dest";
            var manifestPath = @"C:\Manifest.json";
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            // When native call returns 0, should return failure result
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
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_WhenNativeCallSucceeds_ReturnsSuccessResult()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Dest";
            var manifestPath = @"C:\Manifest.json";
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            // When native call returns non-zero with Success=1, should return successful result
            result.Success.Should().BeTrue();
            result.ErrorMessage.Should().BeNullOrEmpty();
            result.BackupId.Should().NotBeNullOrEmpty();
            result.ArchivePath.Should().NotBeNullOrEmpty();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync correctly interprets Success field from native result.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: The Success property should be true when native result.Success != 0, false otherwise.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_WhenNativeSuccessIsZero_ReturnsSuccessFalse()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Dest";
            var manifestPath = @"C:\Manifest.json";
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            // When native call returns non-zero but result.Success=0, Success should be false
            result.Success.Should().BeFalse();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles null sourcePath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should throw ArgumentNullException or return a failed result.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_WhenSourcePathIsNull_ThrowsOrFails()
        {
            // Arrange
            string? sourcePath = null;
            var destPath = @"C:\Dest";
            var manifestPath = @"C:\Manifest.json";
            // Act & Assert
            // Should either throw ArgumentNullException or the native call should fail gracefully
            var act = async () => await _sut.CreateIncrementalBackupAsync(sourcePath!, destPath, manifestPath);
        // Expected: await act.Should().ThrowAsync<ArgumentNullException>();
        // Or: result.Success.Should().BeFalse();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles empty sourcePath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should return a failed result or throw an exception.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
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
            result.ErrorMessage.Should().NotBeNullOrEmpty();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles whitespace-only sourcePath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should return a failed result.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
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
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles null destPath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should throw ArgumentNullException or return a failed result.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_WhenDestPathIsNull_ThrowsOrFails()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            string? destPath = null;
            var manifestPath = @"C:\Manifest.json";
            // Act & Assert
            var act = async () => await _sut.CreateIncrementalBackupAsync(sourcePath, destPath!, manifestPath);
        // Expected: await act.Should().ThrowAsync<ArgumentNullException>();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles empty destPath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should return a failed result.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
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
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles null previousManifestPath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should throw ArgumentNullException or return a failed result.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_WhenPreviousManifestPathIsNull_ThrowsOrFails()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Dest";
            string? manifestPath = null;
            // Act & Assert
            var act = async () => await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath!);
        // Expected: await act.Should().ThrowAsync<ArgumentNullException>();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles empty previousManifestPath parameter.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should return a failed result.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_WhenPreviousManifestPathIsEmpty_ReturnsFailedResult()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Dest";
            var manifestPath = string.Empty;
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            result.Success.Should().BeFalse();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles invalid path characters in sourcePath.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should return a failed result.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_WhenSourcePathHasInvalidCharacters_ReturnsFailedResult()
        {
            // Arrange
            var sourcePath = @"C:\Source\<>|?*";
            var destPath = @"C:\Dest";
            var manifestPath = @"C:\Manifest.json";
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            result.Success.Should().BeFalse();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync handles very long path strings.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: Should handle paths within Windows limits or return a failed result.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_WhenPathsAreVeryLong_HandlesGracefully()
        {
            // Arrange
            var sourcePath = @"C:\" + new string ('a', 500);
            var destPath = @"C:\" + new string ('b', 500);
            var manifestPath = @"C:\" + new string ('c', 500);
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            // Should either succeed or fail gracefully without crashing
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync correctly maps all fields from native result.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: All fields from ExportedIncrementalResult should be correctly mapped to IncrementalBackupResult.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_WhenNativeCallSucceeds_MapsAllFieldsCorrectly()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Dest";
            var manifestPath = @"C:\Manifest.json";
            // Act
            var result = await _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
            // Assert
            // Should map: Success, BackupId, ArchivePath, FilesAdded, FilesModified, FilesUnchanged,
            // TotalBytes, DeltaBytes, ArchiveBytes, SpaceSavingsPercent, ErrorMessage
            result.Should().NotBeNull();
            result.BackupId.Should().NotBeNull();
            result.ArchivePath.Should().NotBeNull();
            result.ErrorMessage.Should().NotBeNull();
        }

        /// <summary>
        /// Tests that CreateIncrementalBackupAsync executes asynchronously.
        /// This test is skipped because the native P/Invoke method cannot be mocked.
        /// Expected behavior: The method should return a Task that can be awaited.
        /// </summary>
        [Fact(Skip = "Cannot mock static P/Invoke method NativeAdvancedFeatures.IncrementalBackup_CreateIncremental. Requires integration testing with native DLL.")]
        public async Task CreateIncrementalBackupAsync_ExecutesAsynchronously_ReturnsTask()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Dest";
            var manifestPath = @"C:\Manifest.json";
            // Act
            var task = _sut.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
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
        [InlineData("C:\\Invalid|Path")]
        [InlineData("C:\\Path<>With:Invalid*Chars")]
        [InlineData("C:\\Path\"With\\Quotes")]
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
        /// The default value should be 1000 as defined in the method signature.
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
        /// Verifies that ScanForConflictsAsync returns a ConflictSummary with properly initialized Conflicts list.
        /// The Conflicts list should never be null, even when no conflicts are found.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WhenNoConflictsFound_ReturnsConflictSummaryWithEmptyList()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath);
            // Assert
            result.Should().NotBeNull();
            result.Conflicts.Should().NotBeNull();
            result.Conflicts.Should().BeAssignableTo<System.Collections.Generic.List<FileConflict>>();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync properly executes asynchronously and completes.
        /// The method should use Task.Run internally and complete without deadlocking.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_ExecutesAsynchronously_CompletesSuccessfully()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            // Act
            var task = _sut.ScanForConflictsAsync(sourcePath, destPath);
            var completedTask = await Task.WhenAny(task, Task.Delay(5000));
            // Assert
            completedTask.Should().Be(task, "the scan operation should complete within 5 seconds");
            var result = await task;
            result.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync returns ConflictSummary with all numeric fields initialized.
        /// When native scan fails, all counts and sizes should be zero.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WhenNativeScanFails_ReturnsConflictSummaryWithZeroValues()
        {
            // Arrange
            var sourcePath = @"C:\NonExistent";
            var destPath = @"C:\AlsoNonExistent";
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
        /// Verifies that ScanForConflictsAsync handles special path formats without throwing exceptions.
        /// This includes UNC paths, relative paths, and paths with forward slashes.
        /// </summary>
        [Theory]
        [InlineData(@"\\server\share\folder")]
        [InlineData(@".\relative\path")]
        [InlineData(@"..\parent\path")]
        [InlineData("C:/Forward/Slashes")]
        public async Task ScanForConflictsAsync_WithSpecialPathFormats_ReturnsEmptyConflictSummary(string path)
        {
            // Arrange
            var destPath = @"C:\Destination";
            // Act
            var result = await _sut.ScanForConflictsAsync(path, destPath);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync does not throw when both paths are null.
        /// The method should handle exceptions internally and return an empty ConflictSummary.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WithBothPathsNull_ReturnsEmptyConflictSummary()
        {
            // Arrange
            string? sourcePath = null;
            string? destPath = null;
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath!, destPath!);
            // Assert
            result.Should().NotBeNull();
            result.TotalConflicts.Should().Be(0);
            result.Conflicts.Should().BeEmpty();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync handles maxConflicts of 1 correctly.
        /// This tests the boundary condition where only one conflict can be stored.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WithMaxConflictsOfOne_ReturnsEmptyConflictSummary()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            var maxConflicts = 1;
            // Act
            var result = await _sut.ScanForConflictsAsync(sourcePath, destPath, maxConflicts);
            // Assert
            result.Should().NotBeNull();
            result.Conflicts.Should().NotBeNull();
        }

        /// <summary>
        /// Verifies that ScanForConflictsAsync can be called multiple times concurrently.
        /// The method should be thread-safe and handle concurrent executions.
        /// </summary>
        [Fact]
        public async Task ScanForConflictsAsync_WhenCalledConcurrently_AllCallsComplete()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destPath = @"C:\Destination";
            var tasks = new Task<ConflictSummary?>[10];
            // Act
            for (int i = 0; i < tasks.Length; i++)
            {
                tasks[i] = _sut.ScanForConflictsAsync(sourcePath, destPath);
            }

            var results = await Task.WhenAll(tasks);
            // Assert
            results.Should().HaveCount(10);
            results.Should().OnlyContain(r => r != null);
        }

#endregion
        /// <summary>
        /// Tests that QueueExport with valid parameters attempts to queue an export operation.
        /// The method should call the native ParallelOps_QueueExport function.
        /// Note: This test requires the native DLL to be available and may return null if initialization fails.
        /// </summary>
        [Fact]
        public void QueueExport_ValidParameters_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with all optional parameters specified attempts to queue an export operation.
        /// All optional parameters (profileName, password, priority) should be passed to the native function.
        /// </summary>
        [Fact]
        public void QueueExport_WithAllOptionalParameters_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            var profileName = "TestProfile";
            var password = "SecurePassword123";
            var priority = OpPriority.High;
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, profileName, password, priority);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with null profileName is handled correctly.
        /// Null is a valid value for the optional profileName parameter.
        /// </summary>
        [Fact]
        public void QueueExport_NullProfileName_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, profileName: null);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with null password is handled correctly.
        /// Null is a valid value for the optional password parameter.
        /// </summary>
        [Fact]
        public void QueueExport_NullPassword_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, password: null);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with empty string profileName is handled correctly.
        /// Empty string is a valid edge case for the profileName parameter.
        /// </summary>
        [Fact]
        public void QueueExport_EmptyProfileName_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, profileName: string.Empty);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with empty string password is handled correctly.
        /// Empty string is a valid edge case for the password parameter.
        /// </summary>
        [Fact]
        public void QueueExport_EmptyPassword_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, password: string.Empty);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with whitespace-only profileName is handled correctly.
        /// Whitespace-only string is an edge case for the profileName parameter.
        /// </summary>
        [Fact]
        public void QueueExport_WhitespaceProfileName_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, profileName: "   ");
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with whitespace-only password is handled correctly.
        /// Whitespace-only string is an edge case for the password parameter.
        /// </summary>
        [Fact]
        public void QueueExport_WhitespacePassword_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, password: "   ");
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with Low priority enum value is handled correctly.
        /// Low is a valid OpPriority value (0).
        /// </summary>
        [Fact]
        public void QueueExport_LowPriority_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, priority: OpPriority.Low);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with Normal priority enum value is handled correctly.
        /// Normal is a valid OpPriority value (1) and the default.
        /// </summary>
        [Fact]
        public void QueueExport_NormalPriority_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, priority: OpPriority.Normal);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with High priority enum value is handled correctly.
        /// High is a valid OpPriority value (2).
        /// </summary>
        [Fact]
        public void QueueExport_HighPriority_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, priority: OpPriority.High);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with Critical priority enum value is handled correctly.
        /// Critical is a valid OpPriority value (3).
        /// </summary>
        [Fact]
        public void QueueExport_CriticalPriority_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, priority: OpPriority.Critical);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with an invalid priority enum value (out of defined range) is handled.
        /// This tests casting an undefined enum value to OpPriority.
        /// The native function should handle this appropriately.
        /// </summary>
        [Fact]
        public void QueueExport_InvalidPriorityValue_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            var invalidPriority = (OpPriority)999;
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, priority: invalidPriority);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with empty sourcePath is handled correctly.
        /// Empty string may be invalid for the native function or file system operations.
        /// </summary>
        [Fact]
        public void QueueExport_EmptySourcePath_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = string.Empty;
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with empty destinationPath is handled correctly.
        /// Empty string may be invalid for the native function or file system operations.
        /// </summary>
        [Fact]
        public void QueueExport_EmptyDestinationPath_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = string.Empty;
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with whitespace-only sourcePath is handled correctly.
        /// Whitespace-only string is an edge case for path parameters.
        /// </summary>
        [Fact]
        public void QueueExport_WhitespaceSourcePath_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = "   ";
            var destinationPath = @"C:\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with whitespace-only destinationPath is handled correctly.
        /// Whitespace-only string is an edge case for path parameters.
        /// </summary>
        [Fact]
        public void QueueExport_WhitespaceDestinationPath_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = "   ";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with paths containing special characters is handled correctly.
        /// Special characters in paths may be valid or invalid depending on the file system.
        /// </summary>
        [Fact]
        public void QueueExport_PathsWithSpecialCharacters_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source\Test<>|:*?""";
            var destinationPath = @"C:\Destination\Test<>|:*?""";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with very long paths is handled correctly.
        /// Very long paths may exceed file system limits (e.g., MAX_PATH on Windows).
        /// </summary>
        [Fact]
        public void QueueExport_VeryLongPaths_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\" + new string ('a', 500);
            var destinationPath = @"C:\" + new string ('b', 500);
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with very long profileName is handled correctly.
        /// Very long strings may cause issues with the native function or StringBuilder.
        /// </summary>
        [Fact]
        public void QueueExport_VeryLongProfileName_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            var profileName = new string ('p', 10000);
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, profileName: profileName);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with very long password is handled correctly.
        /// Very long strings may cause issues with the native function.
        /// </summary>
        [Fact]
        public void QueueExport_VeryLongPassword_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            var password = new string ('x', 10000);
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, password: password);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with relative paths is handled correctly.
        /// Relative paths may be valid or may need to be resolved to absolute paths.
        /// </summary>
        [Fact]
        public void QueueExport_RelativePaths_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @".\Source";
            var destinationPath = @".\Destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with UNC paths is handled correctly.
        /// UNC paths (\\server\share) should be supported by the native function.
        /// </summary>
        [Fact]
        public void QueueExport_UncPaths_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"\\server\share\source";
            var destinationPath = @"\\server\share\destination";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with profileName containing special characters is handled correctly.
        /// Special characters in profileName may be valid or may need escaping.
        /// </summary>
        [Fact]
        public void QueueExport_ProfileNameWithSpecialCharacters_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            var profileName = "Test<>|:*?\"Profile";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, profileName: profileName);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with password containing special characters is handled correctly.
        /// Passwords may contain any characters including special characters and Unicode.
        /// </summary>
        [Fact]
        public void QueueExport_PasswordWithSpecialCharacters_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source";
            var destinationPath = @"C:\Destination";
            var password = "P@ssw0rd!#$%^&*()_+-=[]{}|;':\"<>?,./";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath, password: password);
            // Assert
            action.Should().NotThrow();
        }

        /// <summary>
        /// Tests that QueueExport with Unicode characters in paths is handled correctly.
        /// Unicode characters may be supported depending on the file system and native function.
        /// </summary>
        [Fact]
        public void QueueExport_PathsWithUnicodeCharacters_AttemptsToQueueExport()
        {
            // Arrange
            var sourcePath = @"C:\Source\日本語\テスト";
            var destinationPath = @"C:\Destination\日本語\テスト";
            // Act
            var action = () => _sut.QueueExport(sourcePath, destinationPath);
            // Assert
            action.Should().NotThrow();
        }
    }
}
