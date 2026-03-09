// ============================================================================
// ErrorHandling.hpp - Centralized Error Management
// OpenWizz Profile Migration Tool
//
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

#pragma once

#include <string>
#include <optional>
#include <type_traits>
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
    // Typed Result Structure - OwResult<T>
    // Carries a value on success, or an error on failure.
    // =========================================================================

    template <typename T>
    class OwResultT {
    public:
        OwResultT() = default;

        explicit operator bool() const noexcept { return m_success; }

        bool IsSuccess() const noexcept { return m_success; }
        const OwError& Error() const noexcept { return m_error; }

        /// Access the held value (undefined behavior if !IsSuccess())
        T& Value() & { return *m_value; }
        const T& Value() const& { return *m_value; }
        T&& Value() && { return std::move(*m_value); }

        /// Try to move the value out; returns std::nullopt on error
        std::optional<T> TakeValue() {
            if (m_success && m_value.has_value())
                return std::move(m_value);
            return std::nullopt;
        }

        /// Convert to the non-typed OwResult (drops the value)
        OwResult ToBase() const {
            OwResult r;
            r.success = m_success;
            r.error = m_error;
            return r;
        }

        // -- factories -------------------------------------------------------

        static OwResultT Ok(T value) {
            OwResultT r;
            r.m_success = true;
            r.m_error.code = OwErrorCode::OK;
            r.m_value = std::move(value);
            return r;
        }

        static OwResultT Fail(const OwError& err) {
            OwResultT r;
            r.m_success = false;
            r.m_error = err;
            return r;
        }

        static OwResultT Fail(OwErrorCode code, const std::wstring& msg,
                              const std::wstring& mod = L"") {
            OwError e;
            e.code = code;
            e.message = msg;
            e.module = mod;
            return Fail(e);
        }

    private:
        bool m_success = false;
        OwError m_error;
        std::optional<T> m_value;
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
