// ============================================================================
// CoreApi.hpp - Core Migration Engine API
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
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
#include <vector>
#include <memory>
#include <functional>
#include "ErrorHandling.hpp"

namespace MigrationTool {

    // Forward declarations
    class VssHelper;
    class ProfileManager;
    struct ExportOptions;
    struct ImportOptions;

    // =========================================================================
    // Progress Callback Type
    // =========================================================================
    
    /// <summary>
    /// Progress callback function type
    /// Parameters: status message, percent complete (0-100)
    /// </summary>
    using ProgressCallback = std::function<void(const std::wstring& status, int percent)>;

    // =========================================================================
    // Profile Status Enumeration
    // =========================================================================

    enum class ProfileStatus {
        Active,           // Currently logged in or recently used
        Inactive,         // Not used recently but profile exists
        Domain,           // Domain account (may not have local session)
        DomainCached,     // Domain account with cached credentials
        NeverOpened,      // Profile created but never logged in
        Orphaned,         // Profile exists but user account deleted
        Special           // System/service account
    };

    // =========================================================================
    // Enhanced User Profile Structure
    // =========================================================================

    struct UserProfile {
        std::wstring username;
        std::wstring path;
        std::wstring sid;              // Security Identifier
        ProfileStatus status;
        bool isDomain;                 // Is domain account
        bool hasLocalProfile;          // Has local profile folder
        bool isLoaded;                 // Registry hive currently loaded
        uint64_t profileSize;          // Estimated size in bytes (0 if unknown)
        std::wstring domainName;       // Domain name (empty if local)
        int64_t lastUseTime;           // Last use timestamp (Windows FILETIME)
        
        UserProfile() 
            : status(ProfileStatus::Inactive)
            , isDomain(false)
            , hasLocalProfile(false)
            , isLoaded(false)
            , profileSize(0)
            , lastUseTime(0) {}
    };

    // =========================================================================
    // Core API
    // =========================================================================

    class CoreApi {
    public:
        CoreApi();
        ~CoreApi();

        CoreApi(const CoreApi&) = delete;
        CoreApi& operator=(const CoreApi&) = delete;
        CoreApi(CoreApi&&) noexcept = default;
        CoreApi& operator=(CoreApi&&) noexcept = default;

        /// <summary>
        /// Initializes the API and all subsystems
        /// </summary>
        bool Initialize();

        /// <summary>
        /// Cleans up resources
        /// </summary>
        void Shutdown();

        /// <summary>
        /// Enumerates all user profiles with detailed status information
        /// </summary>
        std::vector<UserProfile> ScanProfiles() const;

        /// <summary>
        /// Set progress callback for export/import operations
        /// </summary>
        void SetProgressCallback(const ProgressCallback& callback);

        /// <summary>
        /// Exports a user profile
        /// </summary>
        OwResult StartExport(const std::wstring& username, const std::wstring& destinationPath);

        /// <summary>
        /// Exports a user profile with custom options
        /// </summary>
        OwResult StartExport(const std::wstring& username, const std::wstring& destinationPath, const struct ExportOptions& options);

        /// <summary>
        /// Imports a user profile
        /// </summary>
        OwResult StartImport(const std::wstring& archivePath, const std::wstring& destinationUser);

        /// <summary>
        /// Imports a user profile with custom options
        /// </summary>
        OwResult StartImport(const std::wstring& archivePath, const std::wstring& destinationUser, const struct ImportOptions& options);

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };

    // =========================================================================
    // Helper Functions
    // =========================================================================

    /// <summary>
    /// Converts ProfileStatus to string
    /// </summary>
    std::wstring ProfileStatusToString(ProfileStatus status);

} // namespace MigrationTool
