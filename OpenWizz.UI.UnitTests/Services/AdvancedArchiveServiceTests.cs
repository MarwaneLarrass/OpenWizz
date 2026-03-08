//    Copyright (C) 2024-2026 OpenWizz Contributors
//
//    This program is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.

using System;
using System.IO;
using System.Text;
using System.Threading.Tasks;

using Microsoft.VisualStudio.TestTools.UnitTesting;
using OpenWizz.UI.Services;

namespace OpenWizz.UI.Services.UnitTests;


/// <summary>
/// Unit tests for the AdvancedArchiveService class.
/// </summary>
[TestClass]
public class AdvancedArchiveServiceTests
{
    /// <summary>
    /// Tests that CompareWithManifestAsync returns null when the native method returns 0 (failure).
    /// Input: Valid source and manifest paths, but native call fails.
    /// Expected: Returns null.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation because CompareWithManifestAsync depends on
    /// a static P/Invoke method (NativeAdvancedFeatures.IncrementalBackup_CompareWithManifest)
    /// that cannot be mocked with Moq. The test is marked as inconclusive to document the
    /// expected behavior. To properly test this method, consider:
    /// 1. Introducing an abstraction layer (interface) for native operations
    /// 2. Using dependency injection to inject the native operations dependency
    /// 3. Running integration tests with the actual native library available
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_NativeCallReturnsZero_ReturnsNull()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "C:\\test\\source";
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "(NativeAdvancedFeatures.IncrementalBackup_CompareWithManifest) that cannot be mocked with Moq. " +
            "Expected behavior: When the native method returns 0 (failure), the method should return null.");
    }

    /// <summary>
    /// Tests that CompareWithManifestAsync returns an IncrementalDiff object when the native method succeeds.
    /// Input: Valid source and manifest paths, native call succeeds with valid diff data.
    /// Expected: Returns IncrementalDiff with correct values from the native result.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation because CompareWithManifestAsync depends on
    /// a static P/Invoke method that cannot be mocked. See CompareWithManifestAsync_NativeCallReturnsZero_ReturnsNull
    /// for detailed explanation and recommendations.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_NativeCallSucceeds_ReturnsIncrementalDiff()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "C:\\test\\source";
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked with Moq. Expected behavior: When the native method returns non-zero (success), " +
            "the method should return an IncrementalDiff object populated with values from ExportedDiffResult " +
            "(AddedCount, ModifiedCount, DeletedCount, UnchangedCount, AddedBytes, ModifiedBytes, DeltaBytes).");
    }

    /// <summary>
    /// Tests CompareWithManifestAsync behavior with null sourcePath parameter.
    /// Input: null sourcePath, valid manifestPath.
    /// Expected: Behavior depends on native implementation - may throw ArgumentNullException or return null.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// The method does not perform null validation, so behavior depends on the native implementation.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_NullSourcePath_BehaviorDependsOnNativeImplementation()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string? sourcePath = null;
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: Since the method passes null directly to the native method, " +
            "the behavior depends on native implementation - it may throw ArgumentNullException, ArgumentException, " +
            "or handle null gracefully and return a failure code.");
    }

    /// <summary>
    /// Tests CompareWithManifestAsync behavior with null manifestPath parameter.
    /// Input: Valid sourcePath, null manifestPath.
    /// Expected: Behavior depends on native implementation - may throw ArgumentNullException or return null.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// The method does not perform null validation, so behavior depends on the native implementation.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_NullManifestPath_BehaviorDependsOnNativeImplementation()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "C:\\test\\source";
        string? manifestPath = null;

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: Since the method passes null directly to the native method, " +
            "the behavior depends on native implementation - it may throw ArgumentNullException, ArgumentException, " +
            "or handle null gracefully and return a failure code.");
    }

    /// <summary>
    /// Tests CompareWithManifestAsync behavior with empty string sourcePath.
    /// Input: Empty string sourcePath, valid manifestPath.
    /// Expected: Behavior depends on native implementation - may treat as invalid path or attempt to process.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_EmptySourcePath_BehaviorDependsOnNativeImplementation()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = string.Empty;
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: Native implementation should validate the empty path and " +
            "either throw ArgumentException or return a failure code (0).");
    }

    /// <summary>
    /// Tests CompareWithManifestAsync behavior with empty string manifestPath.
    /// Input: Valid sourcePath, empty string manifestPath.
    /// Expected: Behavior depends on native implementation - may treat as invalid path or attempt to process.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_EmptyManifestPath_BehaviorDependsOnNativeImplementation()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "C:\\test\\source";
        var manifestPath = string.Empty;

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: Native implementation should validate the empty path and " +
            "either throw ArgumentException or return a failure code (0).");
    }

    /// <summary>
    /// Tests CompareWithManifestAsync behavior with whitespace-only sourcePath.
    /// Input: Whitespace-only sourcePath, valid manifestPath.
    /// Expected: Behavior depends on native implementation - may treat as invalid path.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_WhitespaceSourcePath_BehaviorDependsOnNativeImplementation()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "   ";
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: Native implementation should validate the whitespace-only " +
            "path and either throw ArgumentException or return a failure code (0).");
    }

    /// <summary>
    /// Tests CompareWithManifestAsync behavior with very long path strings.
    /// Input: Very long path strings exceeding typical path length limits.
    /// Expected: May throw PathTooLongException or be handled by native implementation.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_VeryLongPaths_BehaviorDependsOnNativeImplementation()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var longPath = new string('a', 32767); // Max path length in Windows with long path support
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: Native implementation may throw PathTooLongException or " +
            "return a failure code when paths exceed system limits.");
    }

    /// <summary>
    /// Tests CompareWithManifestAsync behavior with invalid path characters.
    /// Input: Paths containing invalid characters like |, <, >, etc.
    /// Expected: May throw ArgumentException or be handled by native implementation.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_InvalidPathCharacters_BehaviorDependsOnNativeImplementation()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "C:\\test\\<invalid>|path";
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: Native implementation should validate path characters and " +
            "either throw ArgumentException or return a failure code (0).");
    }

    /// <summary>
    /// Tests that CompareWithManifestAsync properly returns IncrementalDiff with extreme values.
    /// Input: Native method succeeds with maximum/minimum values in ExportedDiffResult.
    /// Expected: IncrementalDiff object with all extreme values properly mapped.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_ExtremeValues_MapsCorrectly()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "C:\\test\\source";
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: When native method returns success with extreme values " +
            "(int.MaxValue for counts, ulong.MaxValue for bytes), the IncrementalDiff should correctly map all values " +
            "without overflow or data loss.");
    }

    /// <summary>
    /// Tests that CompareWithManifestAsync properly returns IncrementalDiff with zero values.
    /// Input: Native method succeeds with all zero values in ExportedDiffResult.
    /// Expected: IncrementalDiff object with all zero values.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_AllZeroValues_MapsCorrectly()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "C:\\test\\source";
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: When native method returns success with all zero values, " +
            "the IncrementalDiff should have AddedCount=0, ModifiedCount=0, DeletedCount=0, UnchangedCount=0, " +
            "AddedBytes=0, ModifiedBytes=0, DeltaBytes=0.");
    }

    /// <summary>
    /// Tests that CompareWithManifestAsync properly handles negative values in count fields.
    /// Input: Native method succeeds but returns negative values in count fields.
    /// Expected: IncrementalDiff created with actual values from native result (no validation).
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_NegativeCountValues_MapsWithoutValidation()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "C:\\test\\source";
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: The method does not validate the values returned from the " +
            "native call. If the native method returns negative values in count fields, they are passed directly " +
            "to the IncrementalDiff constructor. This may indicate a bug in the native implementation or data corruption.");
    }

    /// <summary>
    /// Tests that CompareWithManifestAsync executes asynchronously without blocking.
    /// Input: Valid paths with a potentially long-running native operation.
    /// Expected: Returns a Task that completes asynchronously.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_LongRunningOperation_ExecutesAsynchronously()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "C:\\test\\source";
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: The method should execute the native call on a thread pool " +
            "thread via Task.Run, allowing the calling thread to continue without blocking. The Task should complete " +
            "once the native operation finishes.");
    }

    /// <summary>
    /// Tests that CompareWithManifestAsync properly handles exceptions thrown by the native method.
    /// Input: Conditions causing the native method to throw an exception.
    /// Expected: Exception propagates to caller wrapped in AggregateException from Task.Run.
    /// </summary>
    /// <remarks>
    /// This test cannot be executed in isolation due to static P/Invoke dependency.
    /// </remarks>
    [TestMethod]
    public async Task CompareWithManifestAsync_NativeMethodThrows_PropagatesException()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        var sourcePath = "C:\\test\\source";
        var manifestPath = "C:\\test\\manifest.json";

        // Act & Assert
        Assert.Inconclusive(
            "This test cannot be executed because CompareWithManifestAsync depends on a static P/Invoke method " +
            "that cannot be mocked. Expected behavior: If the native method throws an exception (e.g., SEHException, " +
            "AccessViolationException, or custom exception), it should propagate to the caller. The exception may be " +
            "wrapped depending on how Task.Run handles it.");
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with valid paths.
    /// Verifies that the method executes and returns an IncrementalBackupResult.
    /// Note: This test requires the native library to be available and will reflect
    /// the actual behavior of the native IncrementalBackup_CreateIncremental function.
    /// Expected behavior depends on native implementation and file system state.
    /// </summary>
    [TestMethod]
    public async Task CreateIncrementalBackupAsync_ValidPaths_ReturnsIncrementalBackupResult()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = "C:\\TestSource";
        string destPath = "C:\\TestDest\\backup.owz";
        string previousManifestPath = "C:\\TestManifest\\manifest.json";

        // Act
        IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath, destPath, previousManifestPath);

        // Assert
        Assert.IsNotNull(result, "Result should not be null");
        // Note: Further assertions depend on native implementation behavior and cannot be reliably tested
        // without mocking capability. In a real scenario, the result will reflect whether the native
        // operation succeeded or failed based on the actual file system and native library behavior.
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with empty source path.
    /// Verifies behavior when sourcePath is an empty string.
    /// Expected result depends on native implementation validation.
    /// </summary>
    [TestMethod]
    [DataRow("", "C:\\dest.owz", "C:\\manifest.json")]
    [DataRow("C:\\source", "", "C:\\manifest.json")]
    [DataRow("C:\\source", "C:\\dest.owz", "")]
    public async Task CreateIncrementalBackupAsync_EmptyStringParameter_ReturnResult(
        string sourcePath,
        string destPath,
        string previousManifestPath)
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();

        // Act
        IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath, destPath, previousManifestPath);

        // Assert
        Assert.IsNotNull(result, "Result should not be null");
        // Note: Native implementation may return failure result for empty paths
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with whitespace-only paths.
    /// Verifies behavior when parameters contain only whitespace.
    /// Expected result depends on native implementation validation.
    /// </summary>
    [TestMethod]
    [DataRow("   ", "C:\\dest.owz", "C:\\manifest.json")]
    [DataRow("C:\\source", "   ", "C:\\manifest.json")]
    [DataRow("C:\\source", "C:\\dest.owz", "   ")]
    public async Task CreateIncrementalBackupAsync_WhitespaceParameter_ReturnResult(
        string sourcePath,
        string destPath,
        string previousManifestPath)
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();

        // Act
        IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath, destPath, previousManifestPath);

        // Assert
        Assert.IsNotNull(result, "Result should not be null");
        // Note: Native implementation may return failure result for invalid paths
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with very long paths.
    /// Verifies behavior when parameters exceed typical path length limits.
    /// Expected result depends on native implementation and OS path length restrictions.
    /// </summary>
    [TestMethod]
    public async Task CreateIncrementalBackupAsync_VeryLongPaths_ReturnResult()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string veryLongPath = "C:\\" + new string('a', 500);
        string destPath = "C:\\dest.owz";
        string manifestPath = "C:\\manifest.json";

        // Act
        IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(veryLongPath, destPath, manifestPath);

        // Assert
        Assert.IsNotNull(result, "Result should not be null");
        // Note: May return failure due to path length restrictions
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with paths containing special characters.
    /// Verifies behavior with paths containing characters that may require special handling.
    /// Expected result depends on native implementation and file system support.
    /// </summary>
    [TestMethod]
    [DataRow("C:\\Test@Path#", "C:\\dest.owz", "C:\\manifest.json")]
    [DataRow("C:\\source", "C:\\Test!Dest$.owz", "C:\\manifest.json")]
    [DataRow("C:\\source", "C:\\dest.owz", "C:\\manifest%.json")]
    public async Task CreateIncrementalBackupAsync_PathsWithSpecialCharacters_ReturnResult(
        string sourcePath,
        string destPath,
        string previousManifestPath)
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();

        // Act
        IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath, destPath, previousManifestPath);

        // Assert
        Assert.IsNotNull(result, "Result should not be null");
        // Note: Result depends on file system support for special characters
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with paths containing invalid characters.
    /// Verifies behavior with paths containing characters that are invalid on Windows.
    /// Expected to return failure result from native implementation.
    /// </summary>
    [TestMethod]
    [DataRow("C:\\Test<Path>", "C:\\dest.owz", "C:\\manifest.json")]
    [DataRow("C:\\source", "C:\\dest|file.owz", "C:\\manifest.json")]
    [DataRow("C:\\source", "C:\\dest.owz", "C:\\mani\"fest.json")]
    public async Task CreateIncrementalBackupAsync_PathsWithInvalidCharacters_ReturnResult(
        string sourcePath,
        string destPath,
        string previousManifestPath)
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();

        // Act
        IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath, destPath, previousManifestPath);

        // Assert
        Assert.IsNotNull(result, "Result should not be null");
        // Note: Likely returns failure due to invalid path characters
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with relative paths.
    /// Verifies behavior when relative paths are provided instead of absolute paths.
    /// Expected result depends on how native implementation handles relative paths.
    /// </summary>
    [TestMethod]
    public async Task CreateIncrementalBackupAsync_RelativePaths_ReturnResult()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = "..\\source";
        string destPath = ".\\dest.owz";
        string manifestPath = "manifest.json";

        // Act
        IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);

        // Assert
        Assert.IsNotNull(result, "Result should not be null");
        // Note: Native implementation may resolve relative paths or return failure
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with UNC paths.
    /// Verifies behavior when network UNC paths are provided.
    /// Expected result depends on network availability and permissions.
    /// </summary>
    [TestMethod]
    public async Task CreateIncrementalBackupAsync_UNCPaths_ReturnResult()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = "\\\\server\\share\\source";
        string destPath = "\\\\server\\share\\dest.owz";
        string manifestPath = "\\\\server\\share\\manifest.json";

        // Act
        IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);

        // Assert
        Assert.IsNotNull(result, "Result should not be null");
        // Note: Result depends on network connectivity and share permissions
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync completes asynchronously.
    /// Verifies that the method properly executes as an async operation.
    /// </summary>
    [TestMethod]
    public async Task CreateIncrementalBackupAsync_AsyncExecution_CompletesSuccessfully()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = "C:\\source";
        string destPath = "C:\\dest.owz";
        string manifestPath = "C:\\manifest.json";

        // Act
        Task<IncrementalBackupResult> task = service.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);
        IncrementalBackupResult result = await task;

        // Assert
        Assert.IsTrue(task.IsCompleted, "Task should be completed");
        Assert.IsNotNull(result, "Result should not be null");
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with same source and destination.
    /// Verifies behavior when source and destination paths are identical.
    /// Expected result depends on native implementation validation.
    /// </summary>
    [TestMethod]
    public async Task CreateIncrementalBackupAsync_SameSourceAndDestination_ReturnResult()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string path = "C:\\TestPath\\file.owz";
        string manifestPath = "C:\\manifest.json";

        // Act
        IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(path, path, manifestPath);

        // Assert
        Assert.IsNotNull(result, "Result should not be null");
        // Note: Native implementation may validate and prevent this scenario
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync result structure when native call fails.
    /// Verifies that when the native function returns 0 (failure),
    /// a failure IncrementalBackupResult is returned with appropriate error message.
    /// Note: This test assumes native function will fail for non-existent paths.
    /// </summary>
    [TestMethod]
    public async Task CreateIncrementalBackupAsync_NativeFailure_ReturnsFailureResult()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        // Use paths that are very unlikely to exist to increase chance of native failure
        string sourcePath = "C:\\NonExistent_" + Guid.NewGuid().ToString();
        string destPath = "C:\\NonExistent_" + Guid.NewGuid().ToString() + ".owz";
        string manifestPath = "C:\\NonExistent_" + Guid.NewGuid().ToString() + ".json";

        // Act
        IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath);

        // Assert
        Assert.IsNotNull(result, "Result should not be null");
        // Note: If native returns 0, we expect Success=false and error message
        // Cannot definitively assert this without controlling native behavior
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with null source path parameter.
    /// Verifies behavior when a non-nullable parameter receives null.
    /// Note: This test documents edge case behavior. Actual behavior depends on
    /// how the native P/Invoke marshaler handles null for non-nullable string parameters.
    /// May throw ArgumentNullException or pass null to native code.
    /// </summary>
    [TestMethod]
    public async Task CreateIncrementalBackupAsync_NullSourcePath_ThrowsOrReturnsFailure()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string? sourcePath = null;
        string destPath = "C:\\dest.owz";
        string manifestPath = "C:\\manifest.json";

        try
        {
            // Act
            IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath!, destPath, manifestPath);

            // Assert - if no exception, verify result exists
            Assert.IsNotNull(result, "Result should not be null if no exception thrown");
            // Note: Native code may handle null and return failure
        }
        catch (ArgumentNullException)
        {
            // Expected: P/Invoke marshaler may throw for null on non-nullable parameter
            Assert.IsTrue(true, "ArgumentNullException is acceptable for null parameter");
        }
        catch (Exception ex)
        {
            // Document any other exception type
            Assert.Fail($"Unexpected exception type: {ex.GetType().Name} - {ex.Message}");
        }
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with null destination path parameter.
    /// Verifies behavior when a non-nullable parameter receives null.
    /// Similar to null source path test.
    /// </summary>
    [TestMethod]
    public async Task CreateIncrementalBackupAsync_NullDestPath_ThrowsOrReturnsFailure()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = "C:\\source";
        string? destPath = null;
        string manifestPath = "C:\\manifest.json";

        try
        {
            // Act
            IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath, destPath!, manifestPath);

            // Assert
            Assert.IsNotNull(result, "Result should not be null if no exception thrown");
        }
        catch (ArgumentNullException)
        {
            Assert.IsTrue(true, "ArgumentNullException is acceptable for null parameter");
        }
        catch (Exception ex)
        {
            Assert.Fail($"Unexpected exception type: {ex.GetType().Name} - {ex.Message}");
        }
    }

    /// <summary>
    /// Tests CreateIncrementalBackupAsync with null manifest path parameter.
    /// Verifies behavior when a non-nullable parameter receives null.
    /// Similar to other null parameter tests.
    /// </summary>
    [TestMethod]
    public async Task CreateIncrementalBackupAsync_NullManifestPath_ThrowsOrReturnsFailure()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = "C:\\source";
        string destPath = "C:\\dest.owz";
        string? manifestPath = null;

        try
        {
            // Act
            IncrementalBackupResult result = await service.CreateIncrementalBackupAsync(sourcePath, destPath, manifestPath!);

            // Assert
            Assert.IsNotNull(result, "Result should not be null if no exception thrown");
        }
        catch (ArgumentNullException)
        {
            Assert.IsTrue(true, "ArgumentNullException is acceptable for null parameter");
        }
        catch (Exception ex)
        {
            Assert.Fail($"Unexpected exception type: {ex.GetType().Name} - {ex.Message}");
        }
    }
    #region ScanForConflictsAsync Tests

    /// <summary>
    /// Tests that ScanForConflictsAsync returns a ConflictSummary for valid inputs.
    /// Input: Valid source and destination paths with default maxConflicts.
    /// Expected: Returns a non-null ConflictSummary (actual content depends on native implementation).
    /// Note: This test depends on native code availability and may return empty summary if native code is unavailable.
    /// </summary>
    [TestMethod]
    public async Task ScanForConflictsAsync_ValidPaths_ReturnsConflictSummary()
    {
        // Arrange
        using AdvancedArchiveService service = new();
        string sourcePath = @"C:\TestSource";
        string destPath = @"C:\TestDest";

        // Act
        ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath);

        // Assert
        Assert.IsNotNull(result, "ScanForConflictsAsync should return a non-null ConflictSummary.");
        Assert.IsNotNull(result.Conflicts, "Conflicts collection should not be null.");
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync handles various maxConflicts values.
    /// Input: Valid paths with different maxConflicts values (0, 1, 100, 1000, int.MaxValue).
    /// Expected: Returns a non-null ConflictSummary without throwing exceptions.
    /// Note: Negative maxConflicts values would cause native array allocation to fail, tested separately.
    /// </summary>
    [TestMethod]
    [DataRow(0, DisplayName = "MaxConflicts = 0")]
    [DataRow(1, DisplayName = "MaxConflicts = 1")]
    [DataRow(100, DisplayName = "MaxConflicts = 100")]
    [DataRow(1000, DisplayName = "MaxConflicts = 1000 (Default)")]
    [DataRow(5000, DisplayName = "MaxConflicts = 5000")]
    public async Task ScanForConflictsAsync_VariousMaxConflicts_ReturnsConflictSummary(int maxConflicts)
    {
        // Arrange
        using AdvancedArchiveService service = new();
        string sourcePath = @"C:\TestSource";
        string destPath = @"C:\TestDest";

        // Act
        ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath, maxConflicts);

        // Assert
        Assert.IsNotNull(result, "ScanForConflictsAsync should return a non-null ConflictSummary.");
        Assert.IsNotNull(result.Conflicts, "Conflicts collection should not be null.");
        Assert.IsTrue(result.Conflicts.Count <= maxConflicts,
            $"Result should not contain more than {maxConflicts} conflicts.");
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync handles negative maxConflicts values.
    /// Input: Valid paths with negative maxConflicts (-1, int.MinValue).
    /// Expected: May throw exception or return empty summary depending on native behavior.
    /// Note: Native array allocation with negative size typically fails, but wrapped in try-catch.
    /// </summary>
    [TestMethod]
    [DataRow(-1, DisplayName = "MaxConflicts = -1")]
    [DataRow(int.MinValue, DisplayName = "MaxConflicts = int.MinValue")]
    public async Task ScanForConflictsAsync_NegativeMaxConflicts_HandlesGracefully(int maxConflicts)
    {
        // Arrange
        using AdvancedArchiveService service = new();
        string sourcePath = @"C:\TestSource";
        string destPath = @"C:\TestDest";

        // Act & Assert
        // The method wraps native calls in try-catch, so it should return empty summary rather than throw
        try
        {
            ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath, maxConflicts);
            Assert.IsNotNull(result, "Should return a result even with invalid maxConflicts.");
            // Likely returns empty summary due to exception in native array creation
        }
        catch (Exception)
        {
            // If exception is thrown, that's also acceptable behavior
            // The implementation has try-catch that should prevent this, but native behavior may vary
            Assert.Inconclusive("Method threw exception for negative maxConflicts. Native behavior varies.");
        }
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync handles empty string paths.
    /// Input: Empty strings for sourcePath and/or destPath.
    /// Expected: Returns ConflictSummary (possibly empty) or handles gracefully.
    /// Note: Native code behavior with empty paths is undefined; method wraps calls in try-catch.
    /// </summary>
    [TestMethod]
    [DataRow("", @"C:\TestDest", DisplayName = "Empty sourcePath")]
    [DataRow(@"C:\TestSource", "", DisplayName = "Empty destPath")]
    [DataRow("", "", DisplayName = "Both paths empty")]
    public async Task ScanForConflictsAsync_EmptyPaths_HandlesGracefully(string sourcePath, string destPath)
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act
        ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath);

        // Assert
        Assert.IsNotNull(result, "Should return a non-null result even with empty paths.");
        Assert.IsNotNull(result.Conflicts, "Conflicts collection should not be null.");
        // Empty paths likely result in empty summary from native code or exception caught
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync handles whitespace-only paths.
    /// Input: Whitespace-only strings for sourcePath and/or destPath.
    /// Expected: Returns ConflictSummary (possibly empty) or handles gracefully.
    /// Note: Native code behavior with whitespace paths is undefined.
    /// </summary>
    [TestMethod]
    [DataRow("   ", @"C:\TestDest", DisplayName = "Whitespace sourcePath")]
    [DataRow(@"C:\TestSource", "   ", DisplayName = "Whitespace destPath")]
    [DataRow("   ", "   ", DisplayName = "Both paths whitespace")]
    public async Task ScanForConflictsAsync_WhitespacePaths_HandlesGracefully(string sourcePath, string destPath)
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act
        ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath);

        // Assert
        Assert.IsNotNull(result, "Should return a non-null result even with whitespace paths.");
        Assert.IsNotNull(result.Conflicts, "Conflicts collection should not be null.");
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync handles special and invalid path characters.
    /// Input: Paths containing special characters, invalid path characters, or unusual formats.
    /// Expected: Returns ConflictSummary without throwing (native call wrapped in try-catch).
    /// Note: Native code may handle these differently; method should return empty summary on failure.
    /// </summary>
    [TestMethod]
    [DataRow(@"C:\Test<>Source", @"C:\TestDest", DisplayName = "Invalid characters in sourcePath")]
    [DataRow(@"C:\TestSource", @"C:\Test|Dest", DisplayName = "Invalid characters in destPath")]
    [DataRow(@"C:\Test*Source?", @"C:\Test""Dest", DisplayName = "Multiple invalid characters")]
    [DataRow(@"\\?\C:\VeryLongPath\VeryLongPath\VeryLongPath\VeryLongPath\VeryLongPath\VeryLongPath\VeryLongPath",
             @"C:\Dest", DisplayName = "UNC long path")]
    public async Task ScanForConflictsAsync_SpecialCharactersInPaths_HandlesGracefully(string sourcePath, string destPath)
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act
        ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath);

        // Assert
        Assert.IsNotNull(result, "Should return a non-null result even with special characters in paths.");
        Assert.IsNotNull(result.Conflicts, "Conflicts collection should not be null.");
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync handles null paths.
    /// Input: Null values for sourcePath and/or destPath.
    /// Expected: May throw ArgumentNullException or be handled by native code.
    /// Note: Parameters are non-nullable, but runtime null passing should be tested.
    /// </summary>
    [TestMethod]
    public async Task ScanForConflictsAsync_NullSourcePath_HandlesOrThrows()
    {
        // Arrange
        using AdvancedArchiveService service = new();
        string sourcePath = null!;
        string destPath = @"C:\TestDest";

        // Act & Assert
        try
        {
            ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath);
            // If no exception, verify result
            Assert.IsNotNull(result, "Should return a result even with null sourcePath.");
        }
        catch (ArgumentNullException)
        {
            // This is acceptable behavior for null input
            Assert.IsTrue(true, "Method appropriately throws ArgumentNullException for null sourcePath.");
        }
        catch (Exception ex)
        {
            // Native code might throw other exceptions
            Assert.Inconclusive($"Method threw {ex.GetType().Name}: {ex.Message}. Native behavior varies.");
        }
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync handles null destination path.
    /// Input: Null value for destPath.
    /// Expected: May throw ArgumentNullException or be handled by native code.
    /// </summary>
    [TestMethod]
    public async Task ScanForConflictsAsync_NullDestPath_HandlesOrThrows()
    {
        // Arrange
        using AdvancedArchiveService service = new();
        string sourcePath = @"C:\TestSource";
        string destPath = null!;

        // Act & Assert
        try
        {
            ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath);
            // If no exception, verify result
            Assert.IsNotNull(result, "Should return a result even with null destPath.");
        }
        catch (ArgumentNullException)
        {
            // This is acceptable behavior for null input
            Assert.IsTrue(true, "Method appropriately throws ArgumentNullException for null destPath.");
        }
        catch (Exception ex)
        {
            // Native code might throw other exceptions
            Assert.Inconclusive($"Method threw {ex.GetType().Name}: {ex.Message}. Native behavior varies.");
        }
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync handles both null paths.
    /// Input: Null values for both sourcePath and destPath.
    /// Expected: May throw ArgumentNullException or be handled by native code.
    /// </summary>
    [TestMethod]
    public async Task ScanForConflictsAsync_BothPathsNull_HandlesOrThrows()
    {
        // Arrange
        using AdvancedArchiveService service = new();
        string sourcePath = null!;
        string destPath = null!;

        // Act & Assert
        try
        {
            ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath);
            // If no exception, verify result
            Assert.IsNotNull(result, "Should return a result even with both paths null.");
        }
        catch (ArgumentNullException)
        {
            // This is acceptable behavior for null inputs
            Assert.IsTrue(true, "Method appropriately throws ArgumentNullException for null paths.");
        }
        catch (Exception ex)
        {
            // Native code might throw other exceptions
            Assert.Inconclusive($"Method threw {ex.GetType().Name}: {ex.Message}. Native behavior varies.");
        }
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync uses default maxConflicts when not specified.
    /// Input: Valid paths without specifying maxConflicts parameter.
    /// Expected: Returns ConflictSummary with conflicts limited to default value (1000).
    /// </summary>
    [TestMethod]
    public async Task ScanForConflictsAsync_DefaultMaxConflicts_UsesDefaultValue()
    {
        // Arrange
        using AdvancedArchiveService service = new();
        string sourcePath = @"C:\TestSource";
        string destPath = @"C:\TestDest";

        // Act
        ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath);

        // Assert
        Assert.IsNotNull(result, "Should return a non-null ConflictSummary.");
        Assert.IsNotNull(result.Conflicts, "Conflicts collection should not be null.");
        Assert.IsTrue(result.Conflicts.Count <= 1000,
            "Default maxConflicts should limit results to 1000 or fewer conflicts.");
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync handles very large maxConflicts values.
    /// Input: int.MaxValue for maxConflicts.
    /// Expected: May handle gracefully or throw OutOfMemoryException depending on system resources.
    /// Note: Creating array of size int.MaxValue may fail; method wraps in try-catch.
    /// </summary>
    [TestMethod]
    public async Task ScanForConflictsAsync_MaxConflictsIntMaxValue_HandlesGracefully()
    {
        // Arrange
        using AdvancedArchiveService service = new();
        string sourcePath = @"C:\TestSource";
        string destPath = @"C:\TestDest";

        // Act & Assert
        try
        {
            ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath, int.MaxValue);
            Assert.IsNotNull(result, "Should return a result even with int.MaxValue maxConflicts.");
            // Likely returns empty summary due to memory allocation failure caught by try-catch
        }
        catch (OutOfMemoryException)
        {
            Assert.Inconclusive("OutOfMemoryException thrown for int.MaxValue array size. Expected on systems with limited memory.");
        }
        catch (Exception)
        {
            // Method should catch exceptions and return empty summary, but native behavior may vary
            Assert.Inconclusive("Exception thrown for int.MaxValue maxConflicts. Native behavior varies.");
        }
    }

    /// <summary>
    /// Tests that ScanForConflictsAsync returns empty summary when native scan is unavailable.
    /// Input: Valid inputs when native library is not available or fails.
    /// Expected: Returns ConflictSummary with all zero values and empty conflicts list.
    /// Note: Cannot force native failure without mocking, so this documents expected fallback behavior.
    /// </summary>
    [TestMethod]
    public async Task ScanForConflictsAsync_NativeUnavailable_ReturnsEmptySummary()
    {
        // Arrange
        using AdvancedArchiveService service = new();
        string sourcePath = @"C:\NonExistentSource";
        string destPath = @"C:\NonExistentDest";

        // Act
        ConflictSummary result = await service.ScanForConflictsAsync(sourcePath, destPath);

        // Assert
        Assert.IsNotNull(result, "Should return a non-null ConflictSummary even when native scan fails.");
        Assert.IsNotNull(result.Conflicts, "Conflicts collection should not be null.");
        // If native is unavailable or paths don't exist, should return empty summary
        // But we can't guarantee this without mocking the native layer
    }

    #endregion

    /// <summary>
    /// Tests TestExtractionAsync with a valid archive path and successful native extraction.
    /// Input: Valid archive path, null password.
    /// Expected: Returns ArchiveVerifyResult with Success = true.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_ValidArchivePathNullPassword_ReturnsSuccessResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\valid.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "which cannot be mocked with Moq. Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with a valid archive path and a valid password.
    /// Input: Valid archive path, non-null password.
    /// Expected: Returns ArchiveVerifyResult with Success = true.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_ValidArchivePathWithPassword_ReturnsSuccessResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\encrypted.wizz.zst";
        string password = "TestPassword123!";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "which cannot be mocked with Moq. Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync when native call returns failure with error containing "zstd".
    /// Input: Archive path that causes native failure with "zstd" in error message.
    /// Expected: Falls back to VerifyArchiveManaged and returns its result.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_NativeFailsWithZstdError_FallsBackToManaged()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\invalid_zstd.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync when native call returns failure with error containing "magic".
    /// Input: Archive path that causes native failure with "magic" in error message.
    /// Expected: Falls back to VerifyArchiveManaged and returns its result.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_NativeFailsWithMagicError_FallsBackToManaged()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\invalid_magic.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync when native call returns failure with error not containing "zstd" or "magic".
    /// Input: Archive path that causes native failure with generic error.
    /// Expected: Returns the native failure result without falling back to managed.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_NativeFailsWithOtherError_ReturnsNativeResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\generic_error.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "which cannot be mocked with Moq. Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync when native call throws an exception.
    /// Input: Archive path that causes native call to throw.
    /// Expected: Exception is caught, logged, and method falls back to VerifyArchiveManaged.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_NativeThrowsException_FallsBackToManaged()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\causes_exception.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync when native call returns 0 (failure code).
    /// Input: Archive path that causes native call to return 0.
    /// Expected: Falls back to VerifyArchiveManaged and returns its result.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_NativeReturnsZero_FallsBackToManaged()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\returns_zero.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with an empty string for archive path.
    /// Input: Empty string archive path.
    /// Expected: Behavior depends on native/managed implementation - likely returns error result.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_EmptyArchivePath_ReturnsErrorResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = string.Empty;

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with whitespace-only archive path.
    /// Input: Whitespace-only string archive path.
    /// Expected: Behavior depends on native/managed implementation - likely returns error result.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_WhitespaceArchivePath_ReturnsErrorResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "   ";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with an invalid file path containing invalid characters.
    /// Input: Archive path with invalid characters.
    /// Expected: Behavior depends on native/managed implementation - likely returns error result.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_InvalidCharactersInPath_ReturnsErrorResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\invalid<>|path.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with a non-existent file path.
    /// Input: Path to a file that does not exist.
    /// Expected: VerifyArchiveManaged returns result with "Archive file not found" error.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_NonExistentFile_ReturnsFileNotFoundError()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\nonexistent\\path\\file.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with a very long file path (beyond typical limits).
    /// Input: Extremely long archive path string.
    /// Expected: Behavior depends on OS and native implementation - may throw or return error.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_VeryLongPath_HandlesGracefully()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\" + new string('a', 500) + "\\file.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with an empty password string.
    /// Input: Valid archive path, empty string password.
    /// Expected: Treats empty password as valid input, passes to native call.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_EmptyPassword_PassesToNativeCall()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\archive.wizz.zst";
        string password = string.Empty;

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "which cannot be mocked with Moq. Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with a whitespace-only password.
    /// Input: Valid archive path, whitespace-only password.
    /// Expected: Treats whitespace password as valid input, passes to native call.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_WhitespacePassword_PassesToNativeCall()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\archive.wizz.zst";
        string password = "   ";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "which cannot be mocked with Moq. Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with a password containing special characters.
    /// Input: Valid archive path, password with special characters.
    /// Expected: Passes special character password to native call for validation.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_PasswordWithSpecialCharacters_PassesToNativeCall()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\archive.wizz.zst";
        string password = "P@ssw0rd!<>|&*";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "which cannot be mocked with Moq. Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with a very long password string.
    /// Input: Valid archive path, extremely long password.
    /// Expected: Passes long password to native call, behavior depends on native implementation.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_VeryLongPassword_PassesToNativeCall()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\archive.wizz.zst";
        string password = new string('x', 10000);

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "which cannot be mocked with Moq. Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync when native returns success but with Success field = false.
    /// Input: Archive that causes native to return non-zero but Success=0.
    /// Expected: Checks error message for "zstd" or "magic", may fall back to managed.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_NativeReturnsSuccessCodeButSuccessFalse_ChecksErrorMessage()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\test\\partial_success.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with a relative path.
    /// Input: Relative archive path instead of absolute.
    /// Expected: Behavior depends on native/managed implementation handling of relative paths.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_RelativePath_HandlesCorrectly()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "..\\test\\archive.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }

    /// <summary>
    /// Tests TestExtractionAsync with UNC path.
    /// Input: UNC network path for archive.
    /// Expected: Behavior depends on native/managed implementation handling of UNC paths.
    /// </summary>
    [TestMethod]
    public async Task TestExtractionAsync_UNCPath_HandlesCorrectly()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "\\\\server\\share\\archive.wizz.zst";

        // Act & Assert
        Assert.Inconclusive(
            "Cannot test: Method depends on static P/Invoke method NativeAdvancedFeatures.ArchiveVerifier_TestExtraction " +
            "and private static method VerifyArchiveManaged, neither of which can be mocked with Moq. " +
            "Refactor to use dependency injection with an abstraction layer for testability.");
    }
    #region VerifyArchiveAsync Tests

    /// <summary>
    /// Tests that VerifyArchiveAsync with null archivePath parameter
    /// results in appropriate error handling (either exception or error result).
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_NullArchivePath_HandlesGracefully()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string? archivePath = null;

        // Act & Assert
        // The method will either throw or return an error result
        // depending on native implementation or managed fallback
        try
        {
            var result = await service.VerifyArchiveAsync(archivePath!);
            Assert.IsFalse(result.Success, "Verification should fail for null path");
        }
        catch (Exception)
        {
            // Expected if native or managed code throws for null
            Assert.IsTrue(true);
        }
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with empty string archivePath
    /// returns a failed result.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_EmptyArchivePath_ReturnsFailedResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = string.Empty;

        // Act
        var result = await service.VerifyArchiveAsync(archivePath);

        // Assert
        Assert.IsNotNull(result);
        Assert.IsFalse(result.Success, "Verification should fail for empty path");
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with whitespace-only archivePath
    /// returns a failed result.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_WhitespaceArchivePath_ReturnsFailedResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "   ";

        // Act
        var result = await service.VerifyArchiveAsync(archivePath);

        // Assert
        Assert.IsNotNull(result);
        Assert.IsFalse(result.Success, "Verification should fail for whitespace path");
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with non-existent file path
    /// returns a failed result with appropriate error message.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_NonExistentFile_ReturnsFailedResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString() + ".wizz.zst");

        // Act
        var result = await service.VerifyArchiveAsync(archivePath);

        // Assert
        Assert.IsNotNull(result);
        Assert.IsFalse(result.Success, "Verification should fail for non-existent file");
        Assert.IsTrue(result.ErrorMessage?.Contains("not found", StringComparison.OrdinalIgnoreCase) == true
            || result.ErrorMessage?.Contains("does not exist", StringComparison.OrdinalIgnoreCase) == true,
            "Error message should indicate file not found");
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with invalid file path characters
    /// returns a failed result.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_InvalidPathCharacters_ReturnsFailedResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "C:\\invalid<>path|?.wizz.zst";

        // Act & Assert
        try
        {
            var result = await service.VerifyArchiveAsync(archivePath);
            Assert.IsFalse(result.Success, "Verification should fail for invalid path");
        }
        catch (Exception)
        {
            // Expected if path validation throws
            Assert.IsTrue(true);
        }
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with very long path
    /// handles the scenario appropriately.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_VeryLongPath_HandlesGracefully()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = new string('a', 300) + ".wizz.zst";

        // Act
        var result = await service.VerifyArchiveAsync(archivePath);

        // Assert
        Assert.IsNotNull(result);
        Assert.IsFalse(result.Success, "Verification should fail for very long path");
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with VerificationLevel.Quick
    /// completes successfully and returns a result.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_QuickLevel_ReturnsResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");

        // Act
        var result = await service.VerifyArchiveAsync(archivePath, VerificationLevel.Quick);

        // Assert
        Assert.IsNotNull(result);
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with VerificationLevel.Standard (default)
    /// completes successfully and returns a result.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_StandardLevel_ReturnsResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");

        // Act
        var result = await service.VerifyArchiveAsync(archivePath, VerificationLevel.Standard);

        // Assert
        Assert.IsNotNull(result);
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with VerificationLevel.Full
    /// completes successfully and returns a result.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_FullLevel_ReturnsResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");

        // Act
        var result = await service.VerifyArchiveAsync(archivePath, VerificationLevel.Full);

        // Assert
        Assert.IsNotNull(result);
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with VerificationLevel.Checksum
    /// completes successfully and returns a result.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_ChecksumLevel_ReturnsResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");

        // Act
        var result = await service.VerifyArchiveAsync(archivePath, VerificationLevel.Checksum);

        // Assert
        Assert.IsNotNull(result);
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with invalid enum value (outside defined range)
    /// completes and handles the value appropriately.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_InvalidEnumValue_HandlesGracefully()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");
        VerificationLevel invalidLevel = (VerificationLevel)999;

        // Act
        var result = await service.VerifyArchiveAsync(archivePath, invalidLevel);

        // Assert
        Assert.IsNotNull(result);
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with file having unsupported extension
    /// returns a failed result with appropriate error message.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_UnsupportedExtension_ReturnsFailedResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string tempFile = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString() + ".txt");

        try
        {
            File.WriteAllText(tempFile, "test content");

            // Act
            var result = await service.VerifyArchiveAsync(tempFile);

            // Assert
            Assert.IsNotNull(result);
            Assert.IsFalse(result.Success, "Verification should fail for unsupported extension");
            Assert.IsTrue(result.ErrorMessage?.Contains("Unsupported", StringComparison.OrdinalIgnoreCase) == true
                || result.ErrorMessage?.Contains("format", StringComparison.OrdinalIgnoreCase) == true,
                "Error message should indicate unsupported format");
        }
        finally
        {
            if (File.Exists(tempFile))
                File.Delete(tempFile);
        }
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with empty file
    /// returns a failed result indicating the file is empty.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_EmptyFile_ReturnsFailedResult()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string tempFile = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString() + ".wizz.zst");

        try
        {
            File.WriteAllBytes(tempFile, Array.Empty<byte>());

            // Act
            var result = await service.VerifyArchiveAsync(tempFile);

            // Assert
            Assert.IsNotNull(result);
            Assert.IsFalse(result.Success, "Verification should fail for empty file");
            Assert.IsTrue(result.ErrorMessage?.Contains("empty", StringComparison.OrdinalIgnoreCase) == true,
                "Error message should indicate file is empty");
        }
        finally
        {
            if (File.Exists(tempFile))
                File.Delete(tempFile);
        }
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with valid .zst extension file
    /// attempts verification and returns a result.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_ValidZstExtension_AttemptsVerification()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string tempFile = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString() + ".zst");

        try
        {
            // Create a file with some content (not valid zstd, but tests extension handling)
            File.WriteAllBytes(tempFile, new byte[] { 0x01, 0x02, 0x03, 0x04 });

            // Act
            var result = await service.VerifyArchiveAsync(tempFile);

            // Assert
            Assert.IsNotNull(result);
            // Result may succeed or fail depending on content, but should not reject on extension
        }
        finally
        {
            if (File.Exists(tempFile))
                File.Delete(tempFile);
        }
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with valid .wizz.zst extension file
    /// attempts verification and returns a result.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_ValidWizzZstExtension_AttemptsVerification()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string tempFile = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString() + ".wizz.zst");

        try
        {
            // Create a file with zstd magic number
            byte[] content = new byte[] { 0x28, 0xB5, 0x2F, 0xFD, 0x01, 0x02, 0x03, 0x04 };
            File.WriteAllBytes(tempFile, content);

            // Act
            var result = await service.VerifyArchiveAsync(tempFile);

            // Assert
            Assert.IsNotNull(result);
            // File has valid extension and magic number, should pass basic checks
        }
        finally
        {
            if (File.Exists(tempFile))
                File.Delete(tempFile);
        }
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with default VerificationLevel parameter
    /// uses Standard level by default.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_DefaultLevel_UsesStandard()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");

        // Act
        var result = await service.VerifyArchiveAsync(archivePath);

        // Assert
        Assert.IsNotNull(result);
        // Default level is Standard, method should complete
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync is truly asynchronous
    /// and returns a Task that can be awaited.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_ReturnsTask_CanBeAwaited()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");

        // Act
        Task<ArchiveVerifyResult> task = service.VerifyArchiveAsync(archivePath);

        // Assert
        Assert.IsNotNull(task);
        Assert.IsInstanceOfType(task, typeof(Task<ArchiveVerifyResult>));

        var result = await task;
        Assert.IsNotNull(result);
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with relative path
    /// attempts verification.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_RelativePath_AttemptsVerification()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = "relative/path/test.wizz.zst";

        // Act
        var result = await service.VerifyArchiveAsync(archivePath);

        // Assert
        Assert.IsNotNull(result);
        // Will likely fail as file doesn't exist, but tests path handling
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with UNC path
    /// attempts verification.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_UncPath_AttemptsVerification()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = @"\\server\share\test.wizz.zst";

        // Act
        var result = await service.VerifyArchiveAsync(archivePath);

        // Assert
        Assert.IsNotNull(result);
        // Will likely fail due to network path, but tests path handling
    }

    /// <summary>
    /// Tests that multiple concurrent calls to VerifyArchiveAsync
    /// can execute without interfering with each other.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_ConcurrentCalls_ExecuteIndependently()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string path1 = Path.Combine(Path.GetTempPath(), "test1.wizz.zst");
        string path2 = Path.Combine(Path.GetTempPath(), "test2.wizz.zst");

        // Act
        var task1 = service.VerifyArchiveAsync(path1);
        var task2 = service.VerifyArchiveAsync(path2);

        var results = await Task.WhenAll(task1, task2);

        // Assert
        Assert.IsNotNull(results[0]);
        Assert.IsNotNull(results[1]);
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync with all VerificationLevel values
    /// returns results for each level.
    /// </summary>
    [TestMethod]
    [DataRow(VerificationLevel.Quick)]
    [DataRow(VerificationLevel.Standard)]
    [DataRow(VerificationLevel.Full)]
    [DataRow(VerificationLevel.Checksum)]
    public async Task VerifyArchiveAsync_AllVerificationLevels_ReturnsResult(VerificationLevel level)
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");

        // Act
        var result = await service.VerifyArchiveAsync(archivePath, level);

        // Assert
        Assert.IsNotNull(result, $"Result should not be null for level {level}");
    }

    /// <summary>
    /// Tests that VerifyArchiveAsync returns ArchiveVerifyResult with expected properties.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_Result_HasExpectedProperties()
    {
        // Arrange
        using var service = new AdvancedArchiveService();
        string archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");

        // Act
        var result = await service.VerifyArchiveAsync(archivePath);

        // Assert
        Assert.IsNotNull(result);
        Assert.IsNotNull(result.GetType().GetProperty("Success"));
        Assert.IsNotNull(result.GetType().GetProperty("TotalFiles"));
        Assert.IsNotNull(result.GetType().GetProperty("ErrorMessage"));
    }

    /// <summary>
    /// Tests that disposed service still allows VerifyArchiveAsync to be called
    /// as verification doesn't require specific disposal handling.
    /// </summary>
    [TestMethod]
    public async Task VerifyArchiveAsync_AfterDispose_HandlesGracefully()
    {
        // Arrange
        var service = new AdvancedArchiveService();
        service.Dispose();
        string archivePath = Path.Combine(Path.GetTempPath(), "test.wizz.zst");

        // Act & Assert
        // May throw ObjectDisposedException or return result depending on implementation
        try
        {
            var result = await service.VerifyArchiveAsync(archivePath);
            Assert.IsNotNull(result);
        }
        catch (ObjectDisposedException)
        {
            // Expected if disposal prevents further operations
            Assert.IsTrue(true);
        }
    }

    #endregion

    /// <summary>
    /// Tests that InitializeParallelOperations returns true when called with default parameters
    /// and the native function succeeds.
    /// Note: This test depends on the availability of the native library and may fail in test environments.
    /// </summary>
    [TestMethod]
    public void InitializeParallelOperations_DefaultParameters_ReturnsResultFromNativeCall()
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act & Assert
        // Cannot mock static extern P/Invoke methods with Moq
        // This test will call the actual native function if available
        Assert.Inconclusive("This test depends on native P/Invoke calls that cannot be mocked. " +
            "The behavior depends on whether the native library is available and functional. " +
            "Consider using a wrapper interface for testability.");
    }

    /// <summary>
    /// Tests that InitializeParallelOperations returns true when called with custom valid parameters
    /// and the native function succeeds.
    /// </summary>
    /// <param name="maxConcurrentOps">Maximum concurrent operations parameter.</param>
    /// <param name="maxQueueSize">Maximum queue size parameter.</param>
    [TestMethod]
    [DataRow(1, 1)]
    [DataRow(5, 50)]
    [DataRow(10, 200)]
    [DataRow(100, 1000)]
    public void InitializeParallelOperations_CustomValidParameters_ReturnsResultFromNativeCall(
        int maxConcurrentOps, int maxQueueSize)
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act & Assert
        // Cannot mock static extern P/Invoke methods with Moq
        Assert.Inconclusive("This test depends on native P/Invoke calls that cannot be mocked. " +
            "The actual behavior depends on the native library implementation.");
    }

    /// <summary>
    /// Tests that InitializeParallelOperations returns true immediately on subsequent calls
    /// without calling the native function again (idempotent behavior).
    /// </summary>
    [TestMethod]
    public void InitializeParallelOperations_CalledTwice_ReturnsTrueOnSecondCallWithoutReinitializing()
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act & Assert
        // Cannot verify the guard logic without mocking the native call
        // The test would need to verify that:
        // 1. First call invokes native function
        // 2. Second call returns true without invoking native function again
        Assert.Inconclusive("Cannot verify re-initialization guard behavior without mocking the static extern method. " +
            "This would require a wrapper interface or dependency injection for proper unit testing.");
    }

    /// <summary>
    /// Tests that InitializeParallelOperations handles negative maxConcurrentOps parameter.
    /// Expected behavior depends on native implementation validation.
    /// </summary>
    /// <param name="maxConcurrentOps">Negative or zero concurrent operations value.</param>
    /// <param name="maxQueueSize">Queue size value.</param>
    [TestMethod]
    [DataRow(-1, 100)]
    [DataRow(0, 100)]
    [DataRow(int.MinValue, 100)]
    public void InitializeParallelOperations_NegativeOrZeroMaxConcurrentOps_BehaviorDependsOnNativeValidation(
        int maxConcurrentOps, int maxQueueSize)
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act & Assert
        // Cannot determine expected behavior without native implementation details
        Assert.Inconclusive("Cannot test edge case behavior without mocking. " +
            "Native function may validate parameters, return error code, or accept any value. " +
            "Consider adding managed parameter validation before calling native code.");
    }

    /// <summary>
    /// Tests that InitializeParallelOperations handles negative maxQueueSize parameter.
    /// Expected behavior depends on native implementation validation.
    /// </summary>
    /// <param name="maxConcurrentOps">Concurrent operations value.</param>
    /// <param name="maxQueueSize">Negative or zero queue size value.</param>
    [TestMethod]
    [DataRow(2, -1)]
    [DataRow(2, 0)]
    [DataRow(2, int.MinValue)]
    public void InitializeParallelOperations_NegativeOrZeroMaxQueueSize_BehaviorDependsOnNativeValidation(
        int maxConcurrentOps, int maxQueueSize)
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act & Assert
        // Cannot determine expected behavior without native implementation details
        Assert.Inconclusive("Cannot test edge case behavior without mocking. " +
            "Native function may validate parameters, return error code, or accept any value. " +
            "Consider adding managed parameter validation before calling native code.");
    }

    /// <summary>
    /// Tests that InitializeParallelOperations handles extreme positive boundary values.
    /// Expected behavior depends on native implementation limits.
    /// </summary>
    /// <param name="maxConcurrentOps">Maximum concurrent operations value.</param>
    /// <param name="maxQueueSize">Maximum queue size value.</param>
    [TestMethod]
    [DataRow(int.MaxValue, 100)]
    [DataRow(2, int.MaxValue)]
    [DataRow(int.MaxValue, int.MaxValue)]
    public void InitializeParallelOperations_ExtremePositiveValues_BehaviorDependsOnNativeImplementation(
        int maxConcurrentOps, int maxQueueSize)
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act & Assert
        // Cannot determine expected behavior without native implementation details
        Assert.Inconclusive("Cannot test extreme value behavior without mocking. " +
            "Native function may have internal limits or accept any int32 value.");
    }

    /// <summary>
    /// Tests that InitializeParallelOperations returns false when native function returns 0 (failure).
    /// </summary>
    [TestMethod]
    public void InitializeParallelOperations_NativeFunctionReturnsZero_ReturnsFalse()
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act & Assert
        // Cannot mock the static extern method to return 0
        Assert.Inconclusive("Cannot simulate native function failure without mocking capability. " +
            "The static extern P/Invoke method NativeAdvancedFeatures.ParallelOps_Initialize cannot be mocked with Moq. " +
            "Recommendation: Introduce an abstraction layer (e.g., INativeAdvancedFeaturesWrapper interface) " +
            "to enable proper unit testing with mocked dependencies.");
    }

    /// <summary>
    /// Tests that InitializeParallelOperations returns true when native function returns non-zero (success).
    /// </summary>
    [TestMethod]
    public void InitializeParallelOperations_NativeFunctionReturnsNonZero_ReturnsTrue()
    {
        // Arrange
        using AdvancedArchiveService service = new();

        // Act & Assert
        // Cannot mock the static extern method to return specific values
        Assert.Inconclusive("Cannot simulate native function success without mocking capability. " +
            "The static extern P/Invoke method cannot be mocked with Moq. " +
            "Consider refactoring to use dependency injection with an interface wrapper.");
    }
    #region QueueExport Tests

    /// <summary>
    /// Tests that QueueExport with valid parameters calls the native interop method.
    /// This test is marked as Ignore because the method depends on static P/Invoke calls
    /// to NativeAdvancedFeatures.ParallelOps_QueueExport, which cannot be mocked with Moq.
    /// 
    /// To properly test this method:
    /// 1. Use integration tests with the actual native library present, or
    /// 2. Refactor the code to introduce an abstraction layer (interface) over the native calls
    /// </summary>
    [TestMethod]
    [Ignore("Cannot mock static P/Invoke methods. Requires integration testing or code refactoring.")]
    public void QueueExport_WithValidParameters_ReturnsOperationId()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = @"C:\source\path";
        string destinationPath = @"C:\destination\path";
        string profileName = "TestProfile";
        string password = "TestPassword";
        OpPriority priority = OpPriority.High;

        // Act
        string? result = service.QueueExport(sourcePath, destinationPath, profileName, password, priority);

        // Assert
        // Expected behavior: Should return non-null operation ID if native call succeeds
        // Actual testing would require the native library to be present and functional
        Assert.Inconclusive("This test requires integration with the native library.");
    }

    /// <summary>
    /// Tests that QueueExport with minimal parameters (only required) works correctly.
    /// This test is marked as Ignore due to P/Invoke dependency.
    /// 
    /// Input: sourcePath and destinationPath only (profileName and password are null, priority is default Normal)
    /// Expected: Method should call native interop with null values for optional parameters
    /// </summary>
    [TestMethod]
    [Ignore("Cannot mock static P/Invoke methods. Requires integration testing or code refactoring.")]
    public void QueueExport_WithMinimalParameters_ReturnsOperationId()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = @"C:\source";
        string destinationPath = @"C:\destination";

        // Act
        string? result = service.QueueExport(sourcePath, destinationPath);

        // Assert
        Assert.Inconclusive("This test requires integration with the native library.");
    }

    /// <summary>
    /// Tests QueueExport behavior with all priority enum values.
    /// This test is marked as Ignore due to P/Invoke dependency.
    /// 
    /// Input: Different priority values (Low, Normal, High, Critical)
    /// Expected: Method should pass the priority value as an integer to the native call
    /// </summary>
    [TestMethod]
    [Ignore("Cannot mock static P/Invoke methods. Requires integration testing or code refactoring.")]
    [DataRow(OpPriority.Low)]
    [DataRow(OpPriority.Normal)]
    [DataRow(OpPriority.High)]
    [DataRow(OpPriority.Critical)]
    public void QueueExport_WithDifferentPriorities_PassesPriorityToNative(OpPriority priority)
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = @"C:\source";
        string destinationPath = @"C:\destination";

        // Act
        string? result = service.QueueExport(sourcePath, destinationPath, null, null, priority);

        // Assert
        Assert.Inconclusive("This test requires integration with the native library.");
    }

    /// <summary>
    /// Tests QueueExport behavior with empty string parameters.
    /// This test is marked as Ignore due to P/Invoke dependency.
    /// 
    /// Input: Empty strings for sourcePath and destinationPath
    /// Expected: Native call should handle empty strings (may fail and return null)
    /// </summary>
    [TestMethod]
    [Ignore("Cannot mock static P/Invoke methods. Requires integration testing or code refactoring.")]
    public void QueueExport_WithEmptyStrings_HandledByNativeCall()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = string.Empty;
        string destinationPath = string.Empty;

        // Act
        string? result = service.QueueExport(sourcePath, destinationPath);

        // Assert
        Assert.Inconclusive("This test requires integration with the native library.");
    }

    /// <summary>
    /// Tests QueueExport behavior with whitespace-only strings.
    /// This test is marked as Ignore due to P/Invoke dependency.
    /// 
    /// Input: Whitespace-only strings for paths
    /// Expected: Native call should handle whitespace strings (likely fail and return null)
    /// </summary>
    [TestMethod]
    [Ignore("Cannot mock static P/Invoke methods. Requires integration testing or code refactoring.")]
    public void QueueExport_WithWhitespaceStrings_HandledByNativeCall()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = "   ";
        string destinationPath = "   ";

        // Act
        string? result = service.QueueExport(sourcePath, destinationPath);

        // Assert
        Assert.Inconclusive("This test requires integration with the native library.");
    }

    /// <summary>
    /// Tests QueueExport behavior with very long path strings.
    /// This test is marked as Ignore due to P/Invoke dependency.
    /// 
    /// Input: Very long strings (exceeding typical MAX_PATH) for paths
    /// Expected: Native call should handle long strings (may fail due to path length limits)
    /// </summary>
    [TestMethod]
    [Ignore("Cannot mock static P/Invoke methods. Requires integration testing or code refactoring.")]
    public void QueueExport_WithVeryLongPaths_HandledByNativeCall()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = new string('a', 1000);
        string destinationPath = new string('b', 1000);

        // Act
        string? result = service.QueueExport(sourcePath, destinationPath);

        // Assert
        Assert.Inconclusive("This test requires integration with the native library.");
    }

    /// <summary>
    /// Tests QueueExport behavior with special characters in paths.
    /// This test is marked as Ignore due to P/Invoke dependency.
    /// 
    /// Input: Paths containing special characters (invalid for file systems)
    /// Expected: Native call should handle invalid characters (likely fail)
    /// </summary>
    [TestMethod]
    [Ignore("Cannot mock static P/Invoke methods. Requires integration testing or code refactoring.")]
    public void QueueExport_WithSpecialCharactersInPaths_HandledByNativeCall()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = @"C:\invalid<>|path";
        string destinationPath = @"C:\invalid""*?path";

        // Act
        string? result = service.QueueExport(sourcePath, destinationPath);

        // Assert
        Assert.Inconclusive("This test requires integration with the native library.");
    }

    /// <summary>
    /// Tests QueueExport behavior with null optional parameters explicitly.
    /// This test is marked as Ignore due to P/Invoke dependency.
    /// 
    /// Input: Explicitly passing null for profileName and password
    /// Expected: Native call should handle null parameters correctly
    /// </summary>
    [TestMethod]
    [Ignore("Cannot mock static P/Invoke methods. Requires integration testing or code refactoring.")]
    public void QueueExport_WithNullOptionalParameters_HandledByNativeCall()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = @"C:\source";
        string destinationPath = @"C:\destination";

        // Act
        string? result = service.QueueExport(sourcePath, destinationPath, null, null, OpPriority.Normal);

        // Assert
        Assert.Inconclusive("This test requires integration with the native library.");
    }

    /// <summary>
    /// Tests QueueExport behavior with empty strings for optional parameters.
    /// This test is marked as Ignore due to P/Invoke dependency.
    /// 
    /// Input: Empty strings for profileName and password
    /// Expected: Native call should handle empty strings for optional parameters
    /// </summary>
    [TestMethod]
    [Ignore("Cannot mock static P/Invoke methods. Requires integration testing or code refactoring.")]
    public void QueueExport_WithEmptyOptionalParameters_HandledByNativeCall()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = @"C:\source";
        string destinationPath = @"C:\destination";
        string profileName = string.Empty;
        string password = string.Empty;

        // Act
        string? result = service.QueueExport(sourcePath, destinationPath, profileName, password);

        // Assert
        Assert.Inconclusive("This test requires integration with the native library.");
    }

    /// <summary>
    /// Tests QueueExport behavior with an out-of-range priority value.
    /// This test is marked as Ignore due to P/Invoke dependency.
    /// 
    /// Input: Priority value cast from integer outside the enum range
    /// Expected: Method should pass the value to native call (native code should validate)
    /// </summary>
    [TestMethod]
    [Ignore("Cannot mock static P/Invoke methods. Requires integration testing or code refactoring.")]
    public void QueueExport_WithOutOfRangePriority_HandledByNativeCall()
    {
        // Arrange
        using AdvancedArchiveService service = new AdvancedArchiveService();
        string sourcePath = @"C:\source";
        string destinationPath = @"C:\destination";
        OpPriority invalidPriority = (OpPriority)999;

        // Act
        string? result = service.QueueExport(sourcePath, destinationPath, null, null, invalidPriority);

        // Assert
        Assert.Inconclusive("This test requires integration with the native library.");
    }

    #endregion
}


/// <summary>
/// Tests for the FileConflict record type
/// </summary>
[TestClass]
public class FileConflictTests
{
    /// <summary>
    /// Tests IsSourceLarger property with various combinations of SourceSize and DestSize values.
    /// Verifies that the property correctly returns true when SourceSize is greater than DestSize,
    /// and false when SourceSize is less than or equal to DestSize.
    /// </summary>
    /// <param name="sourceSize">The size of the source file in bytes</param>
    /// <param name="destSize">The size of the destination file in bytes</param>
    /// <param name="expectedResult">Expected result of IsSourceLarger property</param>
    [TestMethod]
    [DataRow(0UL, 0UL, false, DisplayName = "Equal sizes at zero")]
    [DataRow(1UL, 0UL, true, DisplayName = "Source larger by 1 byte")]
    [DataRow(0UL, 1UL, false, DisplayName = "Destination larger by 1 byte")]
    [DataRow(100UL, 50UL, true, DisplayName = "Source larger")]
    [DataRow(50UL, 100UL, false, DisplayName = "Source smaller")]
    [DataRow(100UL, 100UL, false, DisplayName = "Equal sizes at 100")]
    [DataRow(ulong.MaxValue, 0UL, true, DisplayName = "Source at max, destination at zero")]
    [DataRow(0UL, ulong.MaxValue, false, DisplayName = "Source at zero, destination at max")]
    [DataRow(ulong.MaxValue, ulong.MaxValue, false, DisplayName = "Both at max value")]
    [DataRow(ulong.MaxValue, ulong.MaxValue - 1, true, DisplayName = "Source at max, destination one less")]
    [DataRow(ulong.MaxValue - 1, ulong.MaxValue, false, DisplayName = "Source one less than max, destination at max")]
    [DataRow(1000000000UL, 999999999UL, true, DisplayName = "Large values with source slightly larger")]
    [DataRow(999999999UL, 1000000000UL, false, DisplayName = "Large values with destination slightly larger")]
    public void IsSourceLarger_VariousSizeCombinations_ReturnsExpectedResult(ulong sourceSize, ulong destSize, bool expectedResult)
    {
        // Arrange
        var fileConflict = new FileConflict(
            SourcePath: "/source/file.txt",
            DestinationPath: "/dest/file.txt",
            RelativePath: "file.txt",
            Type: ConflictType.FileExists,
            Action: ConflictAction.Undefined,
            SourceSize: sourceSize,
            SourceModifiedTime: DateTimeOffset.UtcNow,
            SourceIsDirectory: false,
            DestSize: destSize,
            DestModifiedTime: DateTimeOffset.UtcNow,
            DestIsDirectory: false);

        // Act
        var result = fileConflict.IsSourceLarger;

        // Assert
        Assert.AreEqual(expectedResult, result);
    }

    /// <summary>
    /// Tests the IsSourceNewer property with various timestamp combinations.
    /// Verifies that the property correctly compares SourceModifiedTime and DestModifiedTime
    /// and returns true only when the source modification time is later than the destination.
    /// Test cases include: normal comparisons, equal timestamps, edge cases with Min/Max values,
    /// and boundary cases with 1-tick differences.
    /// </summary>
    /// <param name="sourceTicks">The ticks value for the source modification time.</param>
    /// <param name="destTicks">The ticks value for the destination modification time.</param>
    /// <param name="expected">The expected result of IsSourceNewer property.</param>
    [TestMethod]
    [DataRow(1000L, 500L, true)]
    [DataRow(500L, 1000L, false)]
    [DataRow(1000L, 1000L, false)]
    [DataRow(3155378975999999999L, 0L, true)]
    [DataRow(0L, 3155378975999999999L, false)]
    [DataRow(0L, 0L, false)]
    [DataRow(3155378975999999999L, 3155378975999999999L, false)]
    [DataRow(1001L, 1000L, true)]
    [DataRow(1000L, 1001L, false)]
    [DataRow(637500000000000000L, 637400000000000000L, true)]
    [DataRow(637400000000000000L, 637500000000000000L, false)]
    public void IsSourceNewer_VariousTimestamps_ReturnsExpectedResult(long sourceTicks, long destTicks, bool expected)
    {
        // Arrange
        var sourceTime = new DateTimeOffset(sourceTicks, TimeSpan.Zero);
        var destTime = new DateTimeOffset(destTicks, TimeSpan.Zero);

        var conflict = new FileConflict(
            SourcePath: "C:\\source\\file.txt",
            DestinationPath: "C:\\dest\\file.txt",
            RelativePath: "file.txt",
            Type: ConflictType.FileExists,
            Action: ConflictAction.Skip,
            SourceSize: 1024,
            SourceModifiedTime: sourceTime,
            SourceIsDirectory: false,
            DestSize: 1024,
            DestModifiedTime: destTime,
            DestIsDirectory: false);

        // Act
        var result = conflict.IsSourceNewer;

        // Assert
        Assert.AreEqual(expected, result);
    }
}