// ============================================================================
// OperationResultTests.cs - Unit tests for OperationResult model
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

using FluentAssertions;
using OpenWizz.UI.Models;
using Xunit;

namespace OpenWizz.Tests;

public class OperationResultTests
{
    [Fact]
    public void TemporaryPassword_WhenMessageHasPrefix_ExtractsPassword()
    {
        var result = new OperationResult
        {
            Success = true,
            ErrorMessage = "TEMP_PASSWORD_SET:MyTempPass123"
        };

        result.TemporaryPasswordSet.Should().BeTrue();
        result.TemporaryPassword.Should().Be("MyTempPass123");
    }

    [Fact]
    public void TemporaryPassword_WhenMessageIsNormal_ReturnsNull()
    {
        var result = new OperationResult
        {
            Success = false,
            ErrorMessage = "Access denied"
        };

        result.TemporaryPasswordSet.Should().BeFalse();
        result.TemporaryPassword.Should().BeNull();
    }

    [Fact]
    public void TemporaryPassword_WhenMessageIsEmpty_ReturnsNull()
    {
        var result = new OperationResult { Success = true };

        result.TemporaryPassword.Should().BeNull();
    }
}
