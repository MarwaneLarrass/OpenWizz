// ============================================================================
// ErrorHandling.hpp - Centralized Error Management
// OpenWizz Profile Migration Tool
// ============================================================================

#pragma once

#include <string>
#include <windows.h>

namespace MigrationTool {

    // =========================================================================
    // Error Codes
    // =========================================================================

    enum class OwErrorCode {
        OK = 0,                        // Success
        GENERIC_FAILURE,               // Generic failure
        NOT_ADMIN,                     // Administrator rights required
        PRIVILEGE_MISSING,             // Required privileges not available
        VSS_NOT_AVAILABLE,             // VSS service not available
        VSS_SNAPSHOT_FAILED,           // Failed to create VSS snapshot
        REGISTRY_LOAD_FAILED,          // Failed to load registry hive
        REGISTRY_FIXUP_FAILED,         // Failed to fix registry paths
        FILE_COPY_FAILED,              // File copy operation failed
        PATH_INVALID,                  // Invalid path specified
        USER_NOT_FOUND,                // Target user account not found
        WIFI_EXPORT_FAILED,            // WiFi profile export failed
        WIFI_IMPORT_FAILED,            // WiFi profile import failed
        CONFIG_INVALID,                // Invalid configuration
        OPERATION_CANCELLED,           // Operation cancelled by user
        ARCHIVE_FAILED,                // Archive operation failed
        COMPRESSION_FAILED,            // Compression operation failed
        EXTRACTION_FAILED,             // Extraction operation failed
        DIRECTORY_CREATE_FAILED,       // Directory creation failed
        INTERNAL_EXCEPTION,            // Internal exception occurred
        SYSTEM_ERROR,                  // System error occurred
        OPERATION_NOT_SUPPORTED,       // Operation not supported
        OPERATION_TIMEOUT,             // Operation timeout
        EXTERNAL_TOOL_ERROR,           // External tool error
        INVALID_PARAMETER              // Invalid parameter
    };

    // =========================================================================
    // Error Structure
    // =========================================================================

    struct OwError {
        OwErrorCode code = OwErrorCode::OK;
        std::wstring message;
        std::wstring module;
        std::wstring context;
        DWORD winError = 0;
        HRESULT hResult = S_OK;
    };

    // =========================================================================
    // Result Structure
    // =========================================================================

    struct OwResult {
        bool success = false;
        OwError error;
        std::wstring additionalInfo;
        
        explicit operator bool() const { return success; }
        
        static OwResult Success() {
            OwResult result;
            result.success = true;
            result.error.code = OwErrorCode::OK;
            return result;
        }
        
        static OwResult Failure(const OwError& err) {
            OwResult result;
            result.success = false;
            result.error = err;
            return result;
        }
    };

    // =========================================================================
    // Error Handling Utilities
    // =========================================================================

    class ErrorHandling {
    public:
        ErrorHandling() = delete;

        /// <summary>
        /// Creates an application error
        /// </summary>
        static OwError MakeError(
            OwErrorCode code,
            const std::wstring& message,
            const std::wstring& module = L"");

        /// <summary>
        /// Creates an error from GetLastError()
        /// </summary>
        static OwError FromLastError(
            OwErrorCode mappedCode,
            const std::wstring& module = L"",
            const std::wstring& contextMessage = L"");

        /// <summary>
        /// Creates an error from HRESULT
        /// </summary>
        static OwError FromHResult(
            OwErrorCode mappedCode,
            HRESULT hr,
            const std::wstring& module = L"",
            const std::wstring& contextMessage = L"");

        /// <summary>
        /// Logs an error
        /// </summary>
        static void LogError(const OwError& err);

        /// <summary>
        /// Converts error code to string
        /// </summary>
        static std::wstring ErrorCodeToString(OwErrorCode code);
        
        /// <summary>
        /// Displays error to user with proper formatting
        /// </summary>
        static void DisplayError(const OwError& err);
        
        /// <summary>
        /// Gets user-friendly error message
        /// </summary>
        static std::wstring GetUserFriendlyMessage(OwErrorCode code);
    };

} // namespace MigrationTool
