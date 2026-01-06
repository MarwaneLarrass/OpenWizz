// ============================================================================
// SecurityValidator.hpp
// Security validation and sanitization utilities
//
// Purpose:
// - Validate and sanitize file paths
// - Prevent directory traversal attacks
// - Validate user inputs
// - Audit logging for sensitive operations
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

#pragma once

#include <string>
#include <vector>

namespace MigrationTool {
namespace Security {

    // =========================================================================
    // Path Validation
    // =========================================================================

    /// <summary>
    /// Path validation result
    /// </summary>
    struct PathValidationResult {
        bool isValid;
        std::wstring canonicalPath;  // Normalized absolute path
        std::wstring errorMessage;
    };

    /// <summary>
    /// Validates and normalizes a file path
    /// Checks for:
    /// - Path traversal attempts (..)
    /// - Invalid characters
    /// - Excessive length
    /// - Null bytes
    /// </summary>
    /// <param name="path">Path to validate</param>
    /// <param name="allowRelative">Allow relative paths (default: false)</param>
    /// <returns>Validation result with canonical path</returns>
    PathValidationResult ValidatePath(
        const std::wstring& path, 
        bool allowRelative = false);

    /// <summary>
    /// Checks if a path is within an allowed directory tree
    /// Prevents access outside specified root
    /// </summary>
    /// <param name="path">Path to check</param>
    /// <param name="allowedRoot">Allowed root directory</param>
    /// <returns>true if path is within allowed root</returns>
    bool IsPathWithinRoot(
        const std::wstring& path,
        const std::wstring& allowedRoot);

    /// <summary>
    /// Sanitizes a filename by removing/replacing dangerous characters
    /// </summary>
    /// <param name="filename">Filename to sanitize</param>
    /// <returns>Sanitized filename</returns>
    std::wstring SanitizeFilename(const std::wstring& filename);

    // =========================================================================
    // Input Validation
    // =========================================================================

    /// <summary>
    /// Validates a username for Windows compatibility
    /// </summary>
    /// <param name="username">Username to validate</param>
    /// <returns>true if valid</returns>
    bool ValidateUsername(const std::wstring& username);

    /// <summary>
    /// Validates an archive path (must be .zip and valid path)
    /// </summary>
    /// <param name="archivePath">Archive path to validate</param>
    /// <returns>Validation result</returns>
    PathValidationResult ValidateArchivePath(const std::wstring& archivePath);

    /// <summary>
    /// Checks if a string contains null bytes
    /// </summary>
    /// <param name="str">String to check</param>
    /// <returns>true if contains null bytes</returns>
    bool ContainsNullBytes(const std::wstring& str);

    // =========================================================================
    // Audit Logging
    // =========================================================================

    /// <summary>
    /// Audit event types
    /// </summary>
    enum class AuditEventType {
        ProfileExportStart,
        ProfileExportComplete,
        ProfileExportFailed,
        ProfileImportStart,
        ProfileImportComplete,
        ProfileImportFailed,
        UnauthorizedAccess,
        SecurityViolation,
        PrivilegeElevation
    };

    /// <summary>
    /// Logs a security audit event
    /// </summary>
    /// <param name="eventType">Type of event</param>
    /// <param name="details">Event details</param>
    /// <param name="username">Associated username (optional)</param>
    void LogAuditEvent(
        AuditEventType eventType,
        const std::wstring& details,
        const std::wstring& username = L"");

    // =========================================================================
    // Secure String Handling
    // =========================================================================

    /// <summary>
    /// Secure string that zeros memory on destruction
    /// Use for sensitive data like passwords
    /// </summary>
    class SecureString {
    public:
        SecureString() = default;
        explicit SecureString(const std::wstring& str);
        explicit SecureString(const wchar_t* str);
        
        ~SecureString();

        // Non-copyable, movable
        SecureString(const SecureString&) = delete;
        SecureString& operator=(const SecureString&) = delete;
        SecureString(SecureString&&) noexcept;
        SecureString& operator=(SecureString&&) noexcept;

        const std::wstring& Get() const { return m_data; }
        size_t Length() const { return m_data.length(); }
        bool Empty() const { return m_data.empty(); }
        
        void Clear();

    private:
        std::wstring m_data;
    };

    // =========================================================================
    // File Operation Security
    // =========================================================================

    /// <summary>
    /// Secure file operation options
    /// </summary>
    struct SecureFileOptions {
        bool verifyNoSymlinks = true;     // Fail if path contains symlinks
        bool requireAbsolutePath = true;   // Require absolute paths
        bool checkWritePermissions = true; // Verify write permissions before operation
        uint64_t maxFileSize = 10ULL * 1024 * 1024 * 1024; // 10GB default max
    };

    /// <summary>
    /// Validates file operation is secure
    /// </summary>
    /// <param name="path">File path</param>
    /// <param name="options">Security options</param>
    /// <returns>Validation result</returns>
    PathValidationResult ValidateFileOperation(
        const std::wstring& path,
        const SecureFileOptions& options);

} // namespace Security
} // namespace MigrationTool
