// ============================================================================
// SecurityValidator.cpp
// Implementation of security validation utilities
//
// Copyright (c) 2025 - OpenWizz
// ============================================================================

#include "../include/SecurityValidator.hpp"
#include "../include/Logging.hpp"
#include <filesystem>
#include <algorithm>
#include <cctype>
#include <Windows.h>

namespace fs = std::filesystem;

namespace MigrationTool {
namespace Security {

    // =========================================================================
    // Path Validation Implementation
    // =========================================================================

    PathValidationResult ValidatePath(const std::wstring& path, bool allowRelative) {
        PathValidationResult result{};
        result.isValid = false;

        // Check for empty path
        if (path.empty()) {
            result.errorMessage = L"Path cannot be empty";
            return result;
        }

        // Check for null bytes
        if (ContainsNullBytes(path)) {
            result.errorMessage = L"Path contains null bytes";
            LogAuditEvent(AuditEventType::SecurityViolation, 
                L"Path with null bytes detected: " + path);
            return result;
        }

        // Check length
        if (path.length() > MAX_PATH) {
            result.errorMessage = L"Path exceeds maximum length";
            return result;
        }

        // Check for dangerous patterns (static to avoid per-call heap allocation)
        static const std::vector<std::wstring> dangerousPatterns = {
            L"..",       // Parent directory traversal
            L"\\\\?\\",  // Extended path prefix (allow but validate)
            L"\\\\.\\",  // Device namespace
        };

        // Comprehensive check for ".." traversal
        if (path.find(L"..") != std::wstring::npos) {
            size_t pos = 0;
            while ((pos = path.find(L"..", pos)) != std::wstring::npos) {
                bool isTraversal = false;
                
                // Check if at start of path (e.g., "..\foo")
                if (pos == 0) {
                    isTraversal = true;
                } else {
                    // Check character before ".."
                    wchar_t before = path[pos - 1];
                    if (before == L'\\' || before == L'/' || before == L':') {
                        isTraversal = true;
                    }
                }
                
                // Also check character after ".." if it exists
                size_t afterPos = pos + 2;
                if (isTraversal && afterPos < path.length()) {
                    wchar_t after = path[afterPos];
                    // Valid traversal if followed by separator or end
                    isTraversal = (after == L'\\' || after == L'/' || after == L'\0');
                } else if (isTraversal && afterPos == path.length()) {
                    // ".." at end of path is also traversal
                    isTraversal = true;
                }
                
                if (isTraversal) {
                    result.errorMessage = L"Path contains directory traversal";
                    LogAuditEvent(AuditEventType::SecurityViolation,
                        L"Directory traversal attempt: " + path);
                    return result;
                }
                
                pos++; // Continue searching
            }
        }

        // Try to get canonical path
        std::error_code ec;
        fs::path fsPath(path);

        try {
            // Convert to absolute if needed
            if (!allowRelative && fsPath.is_relative()) {
                result.errorMessage = L"Relative paths not allowed";
                return result;
            }

            // Get canonical path (resolves . and .. and symlinks)
            fs::path canonical;
            if (fs::exists(fsPath, ec)) {
                canonical = fs::canonical(fsPath, ec);
                if (ec) {
                    auto ecMsg = ec.message();
                    result.errorMessage = L"Cannot resolve canonical path: " + 
                        std::wstring(ecMsg.begin(), ecMsg.end());
                    return result;
                }
            }
            else {
                // Path doesn't exist - validate parent
                if (!allowRelative) {
                    canonical = fs::absolute(fsPath, ec);
                    if (ec) {
                        auto ecMsg = ec.message();
                        result.errorMessage = L"Cannot resolve absolute path: " +
                            std::wstring(ecMsg.begin(), ecMsg.end());
                        return result;
                    }
                }
                else {
                    canonical = fsPath;
                }
            }

            result.canonicalPath = canonical.wstring();
            result.isValid = true;

        }
        catch (const fs::filesystem_error& e) {
            result.errorMessage = L"Filesystem error: " + 
                std::wstring(e.what(), e.what() + strlen(e.what()));
            return result;
        }
        catch (...) {
            result.errorMessage = L"Unknown error validating path";
            return result;
        }

        return result;
    }

    bool IsPathWithinRoot(const std::wstring& path, const std::wstring& allowedRoot) {
        auto pathResult = ValidatePath(path, false);
        auto rootResult = ValidatePath(allowedRoot, false);

        if (!pathResult.isValid || !rootResult.isValid) {
            return false;
        }

        // Check if canonical path starts with canonical root
        std::wstring canonicalPath = pathResult.canonicalPath;
        std::wstring canonicalRoot = rootResult.canonicalPath;

        // Ensure root ends with separator
        if (!canonicalRoot.empty() && canonicalRoot.back() != L'\\') {
            canonicalRoot += L'\\';
        }

        // Case-insensitive comparison for Windows
        std::transform(canonicalPath.begin(), canonicalPath.end(), 
                      canonicalPath.begin(), ::towlower);
        std::transform(canonicalRoot.begin(), canonicalRoot.end(), 
                      canonicalRoot.begin(), ::towlower);

        return canonicalPath.find(canonicalRoot) == 0;
    }

    std::wstring SanitizeFilename(const std::wstring& filename) {
        std::wstring sanitized;
        sanitized.reserve(filename.length());

        // Invalid characters for Windows filenames (static to avoid per-call allocation)
        static const std::wstring invalidChars = L"<>:\"/\\|?*";

        for (wchar_t ch : filename) {
            // Check if control character (0-31)
            if (ch < 32) {
                sanitized += L'_';
                continue;
            }

            // Check if invalid character
            if (invalidChars.find(ch) != std::wstring::npos) {
                sanitized += L'_';
                continue;
            }

            sanitized += ch;
        }

        // Trim trailing spaces and dots (Windows doesn't allow)
        while (!sanitized.empty() && 
               (sanitized.back() == L' ' || sanitized.back() == L'.')) {
            sanitized.pop_back();
        }

        // Ensure not empty
        if (sanitized.empty()) {
            sanitized = L"unnamed";
        }

        // Check reserved names
        const std::vector<std::wstring> reservedNames = {
            L"CON", L"PRN", L"AUX", L"NUL",
            L"COM1", L"COM2", L"COM3", L"COM4", L"COM5",
            L"COM6", L"COM7", L"COM8", L"COM9",
            L"LPT1", L"LPT2", L"LPT3", L"LPT4", L"LPT5",
            L"LPT6", L"LPT7", L"LPT8", L"LPT9"
        };

        std::wstring upper = sanitized;
        std::transform(upper.begin(), upper.end(), upper.begin(), ::towupper);

        for (const auto& reserved : reservedNames) {
            if (upper == reserved) {
                sanitized = L"_" + sanitized;
                break;
            }
        }

        return sanitized;
    }

    // =========================================================================
    // Input Validation Implementation
    // =========================================================================

    bool ValidateUsername(const std::wstring& username) {
        if (username.empty() || username.length() > 104) { // Windows limit
            return false;
        }

        // Invalid characters for Windows usernames
        const std::wstring invalidChars = L"\"<>:|*?/\\";

        for (wchar_t ch : username) {
            if (invalidChars.find(ch) != std::wstring::npos) {
                return false;
            }
            // No control characters
            if (ch < 32) {
                return false;
            }
        }

        return true;
    }

    PathValidationResult ValidateArchivePath(const std::wstring& archivePath) {
        auto result = ValidatePath(archivePath, false);
        
        if (!result.isValid) {
            return result;
        }

        // Check file extension
        fs::path p(result.canonicalPath);
        if (p.extension() != L".zip") {
            result.isValid = false;
            result.errorMessage = L"Archive must be a .zip file";
        }

        return result;
    }

    bool ContainsNullBytes(const std::wstring& str) {
        return str.find(L'\0') != std::wstring::npos;
    }

    // =========================================================================
    // Audit Logging Implementation
    // =========================================================================

    void LogAuditEvent(
        AuditEventType eventType,
        const std::wstring& details,
        const std::wstring& username)
    {
        std::wstring eventTypeName;
        LogLevel logLevel = LogLevel::Info;

        switch (eventType) {
        case AuditEventType::ProfileExportStart:
            eventTypeName = L"ProfileExportStart";
            logLevel = LogLevel::Info;
            break;
        case AuditEventType::ProfileExportComplete:
            eventTypeName = L"ProfileExportComplete";
            logLevel = LogLevel::Success;
            break;
        case AuditEventType::ProfileExportFailed:
            eventTypeName = L"ProfileExportFailed";
            logLevel = LogLevel::Error;
            break;
        case AuditEventType::ProfileImportStart:
            eventTypeName = L"ProfileImportStart";
            logLevel = LogLevel::Info;
            break;
        case AuditEventType::ProfileImportComplete:
            eventTypeName = L"ProfileImportComplete";
            logLevel = LogLevel::Success;
            break;
        case AuditEventType::ProfileImportFailed:
            eventTypeName = L"ProfileImportFailed";
            logLevel = LogLevel::Error;
            break;
        case AuditEventType::UnauthorizedAccess:
            eventTypeName = L"UnauthorizedAccess";
            logLevel = LogLevel::Error;
            break;
        case AuditEventType::SecurityViolation:
            eventTypeName = L"SecurityViolation";
            logLevel = LogLevel::Error;
            break;
        case AuditEventType::PrivilegeElevation:
            eventTypeName = L"PrivilegeElevation";
            logLevel = LogLevel::Warn;
            break;
        }

        std::wstring message = L"[AUDIT] " + eventTypeName;
        if (!username.empty()) {
            message += L" User: " + username;
        }
        message += L" - " + details;

        OwLog::Write(logLevel, message, L"Security", eventTypeName);
    }

    // =========================================================================
    // Secure String Implementation
    // =========================================================================

    SecureString::SecureString(const std::wstring& str) : m_data(str) {}
    
    SecureString::SecureString(const wchar_t* str) : m_data(str ? str : L"") {}

    SecureString::~SecureString() {
        Clear();
    }

    SecureString::SecureString(SecureString&& other) noexcept 
        : m_data(std::move(other.m_data))
    {
        other.Clear();
    }

    SecureString& SecureString::operator=(SecureString&& other) noexcept {
        if (this != &other) {
            Clear();
            m_data = std::move(other.m_data);
            other.Clear();
        }
        return *this;
    }

    void SecureString::Clear() {
        if (!m_data.empty()) {
            // Zero out memory
            SecureZeroMemory(&m_data[0], m_data.size() * sizeof(wchar_t));
            m_data.clear();
        }
    }

    // =========================================================================
    // File Operation Security Implementation
    // =========================================================================

    PathValidationResult ValidateFileOperation(
        const std::wstring& path,
        const SecureFileOptions& options)
    {
        auto result = ValidatePath(path, !options.requireAbsolutePath);
        
        if (!result.isValid) {
            return result;
        }

        std::error_code ec;
        fs::path fsPath(result.canonicalPath);

        // Check for symlinks if required
        if (options.verifyNoSymlinks) {
            try {
                if (fs::is_symlink(fsPath, ec)) {
                    result.isValid = false;
                    result.errorMessage = L"Symlinks not allowed";
                    LogAuditEvent(AuditEventType::SecurityViolation,
                        L"Symlink detected: " + path);
                    return result;
                }
            }
            catch (...) {
                // If we can't check, be safe and deny
                result.isValid = false;
                result.errorMessage = L"Cannot verify symlink status";
                return result;
            }
        }

        // Check file size if exists
        if (fs::exists(fsPath, ec) && !ec) {
            try {
                auto fileSize = fs::file_size(fsPath, ec);
                if (!ec && fileSize > options.maxFileSize) {
                    result.isValid = false;
                    result.errorMessage = L"File exceeds maximum allowed size";
                    return result;
                }
            }
            catch (...) {
                // Continue - file might be a directory
            }
        }

        // Check write permissions if required
        if (options.checkWritePermissions) {
            // Try to get parent directory for write check
            fs::path parent = fsPath.parent_path();
            if (fs::exists(parent, ec) && !ec) {
                // Simple write test - try to query status
                fs::file_status status = fs::status(parent, ec);
                if (ec) {
                    result.isValid = false;
                    result.errorMessage = L"Cannot verify write permissions";
                    return result;
                }
                // Note: More sophisticated write permission check could be added here
            }
        }

        return result;
    }

} // namespace Security
} // namespace MigrationTool
