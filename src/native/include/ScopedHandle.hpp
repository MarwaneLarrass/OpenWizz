// ============================================================================
// ScopedHandle.hpp
// Centralized reusable utilities
//
// Responsibilities:
// - Reusable RAII (ScopedHandle)
// - Centralized logging
// - Long path helpers
// - Avoid duplication across modules
//
// Copyright (c) 2025 - MigrationTool
// ============================================================================

#pragma once

#include <string>
#include <windows.h>

namespace MigrationTool {
    namespace OwCommon {

        // =========================================================================
        // RAII - Windows Handle Management
        // =========================================================================

        /// <summary>
        /// RAII class for automatic Windows handle closure
        /// Reusable throughout the project
        /// </summary>
        class ScopedHandle {
        public:
            explicit ScopedHandle(HANDLE h = INVALID_HANDLE_VALUE) : m_handle(h) {
            }

            ~ScopedHandle() {
                if (m_handle && m_handle != INVALID_HANDLE_VALUE) {
                    CloseHandle(m_handle);
                }
            }

            // Non-copyable
            ScopedHandle(const ScopedHandle&) = delete;
            ScopedHandle& operator=(const ScopedHandle&) = delete;

            // Movable
            ScopedHandle(ScopedHandle&& other) noexcept
                : m_handle(other.m_handle) {
                other.m_handle = INVALID_HANDLE_VALUE;
            }

            ScopedHandle& operator=(ScopedHandle&& other) noexcept {
                if (this != &other) {
                    if (m_handle && m_handle != INVALID_HANDLE_VALUE) {
                        CloseHandle(m_handle);
                    }
                    m_handle = other.m_handle;
                    other.m_handle = INVALID_HANDLE_VALUE;
                }
                return *this;
            }

            HANDLE get() const { return m_handle; }
            operator HANDLE() const { return m_handle; }

        private:
            HANDLE m_handle;
        };

        // =========================================================================
        // Centralized Logging
        // =========================================================================

        namespace Logging {

            /// <summary>
            /// Log an information message
            /// </summary>
            void LogInfo(const std::wstring& msg);

            /// <summary>
            /// Log a warning message
            /// </summary>
            void LogWarning(const std::wstring& msg);

            /// <summary>
            /// Log an error message
            /// </summary>
            void LogError(const std::wstring& msg);

            /// <summary>
            /// Log a verbose message (conditional)
            /// </summary>
            void LogVerbose(const std::wstring& msg, bool enabled = false);

        } // namespace Logging

        // =========================================================================
        // Path Helpers
        // =========================================================================

        /// <summary>
        /// Add the \\?\ prefix for long path support (> 260 characters)
        /// Handles local paths (C:\...) and UNC paths (\\server\share)
        /// </summary>
        /// <param name="path">Path to convert</param>
        /// <returns>Path with long path prefix</returns>
        std::wstring EnsureLongPath(const std::wstring& path);

        /// <summary>
        /// Get the system error message for a Windows error code
        /// </summary>
        /// <param name="errorCode">Error code (DWORD or HRESULT)</param>
        /// <returns>Formatted error message</returns>
        std::wstring GetSystemErrorMessage(DWORD errorCode);

    } // namespace OwCommon
} // namespace MigrationTool