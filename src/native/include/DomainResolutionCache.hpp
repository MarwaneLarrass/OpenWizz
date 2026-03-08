// ============================================================================
// DomainResolutionCache.hpp - Cached Domain/SID Resolution
// OpenWizz Profile Migration Tool
//
// Purpose: Provides caching for LookupAccountSidW calls to improve performance
// and handle scenarios where Domain Controller is unreachable.
//
// Features:
// - Thread-safe caching with configurable TTL
// - Graceful handling of DC unreachable errors
// - Cache statistics for diagnostics
// - Fallback extraction from profile path when lookup fails
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#pragma once

#include <Windows.h>
#include <string>
#include <unordered_map>
#include <mutex>
#include <chrono>
#include <optional>
#include <memory>

namespace MigrationTool {

    // =========================================================================
    // Cached Resolution Result
    // =========================================================================

    struct CachedAccountInfo {
        std::wstring username;
        std::wstring domain;
        bool isDomainAccount = false;
        bool lookupSucceeded = false;
        DWORD lastError = 0;
        std::chrono::steady_clock::time_point cachedAt;
        
        /// <summary>
        /// Check if cache entry has expired
        /// </summary>
        bool IsExpired(std::chrono::seconds ttl) const {
            auto now = std::chrono::steady_clock::now();
            return (now - cachedAt) > ttl;
        }
    };

    // =========================================================================
    // Cache Statistics
    // =========================================================================

    struct CacheStatistics {
        uint64_t totalLookups = 0;
        uint64_t cacheHits = 0;
        uint64_t cacheMisses = 0;
        uint64_t lookupFailures = 0;
        uint64_t dcUnreachableErrors = 0;
        uint64_t fallbackExtractions = 0;
        
        double GetHitRate() const {
            return totalLookups > 0 ? 
                (static_cast<double>(cacheHits) / totalLookups) * 100.0 : 0.0;
        }
    };

    // =========================================================================
    // Domain Resolution Cache Interface
    // =========================================================================

    class IDomainResolutionCache {
    public:
        virtual ~IDomainResolutionCache() = default;
        
        /// <summary>
        /// Resolve account information from SID string with caching
        /// </summary>
        /// <param name="sidStr">SID string (e.g., "S-1-5-21-...")</param>
        /// <param name="profilePath">Optional profile path for fallback extraction</param>
        /// <returns>Cached account info, may have lookupSucceeded=false on failure</returns>
        virtual CachedAccountInfo ResolveAccount(
            const std::wstring& sidStr,
            const std::wstring& profilePath = L"") = 0;
        
        /// <summary>
        /// Clear all cached entries
        /// </summary>
        virtual void ClearCache() = 0;
        
        /// <summary>
        /// Get cache statistics
        /// </summary>
        virtual CacheStatistics GetStatistics() const = 0;
        
        /// <summary>
        /// Get current cache size
        /// </summary>
        virtual size_t GetCacheSize() const = 0;
        
        /// <summary>
        /// Set cache TTL (time-to-live)
        /// </summary>
        virtual void SetTTL(std::chrono::seconds ttl) = 0;
    };

    // =========================================================================
    // Domain Resolution Cache Implementation
    // =========================================================================

    class DomainResolutionCache : public IDomainResolutionCache {
    public:
        /// <summary>
        /// Create cache with specified TTL
        /// </summary>
        /// <param name="ttl">Time-to-live for cache entries (default: 5 minutes)</param>
        explicit DomainResolutionCache(
            std::chrono::seconds ttl = std::chrono::seconds(300));
        
        ~DomainResolutionCache() override = default;
        
        // IDomainResolutionCache implementation
        CachedAccountInfo ResolveAccount(
            const std::wstring& sidStr,
            const std::wstring& profilePath = L"") override;
        
        void ClearCache() override;
        CacheStatistics GetStatistics() const override;
        size_t GetCacheSize() const override;
        void SetTTL(std::chrono::seconds ttl) override;
        
    private:
        mutable std::mutex m_mutex;
        std::unordered_map<std::wstring, CachedAccountInfo> m_cache;
        std::chrono::seconds m_ttl;
        CacheStatistics m_stats;
        std::wstring m_computerName;
        
        /// <summary>
        /// Perform actual LookupAccountSidW call
        /// </summary>
        CachedAccountInfo PerformLookup(const std::wstring& sidStr);
        
        /// <summary>
        /// Extract username from profile path as fallback
        /// </summary>
        std::wstring ExtractUsernameFromPath(const std::wstring& path);
        
        /// <summary>
        /// Check if error indicates DC unreachable
        /// </summary>
        bool IsDcUnreachableError(DWORD errorCode);
        
        /// <summary>
        /// Determine if account is domain-based
        /// </summary>
        bool DetermineIsDomainAccount(const std::wstring& domain);
        
        /// <summary>
        /// Log cache operation for diagnostics
        /// </summary>
        void LogCacheOperation(const std::wstring& operation, 
                               const std::wstring& sidStr,
                               const std::wstring& details);
    };

    // =========================================================================
    // Global Cache Singleton Access
    // =========================================================================

    namespace DomainCache {
        
        /// <summary>
        /// Initialize the global domain resolution cache
        /// </summary>
        /// <param name="ttl">Time-to-live for cache entries</param>
        void Initialize(std::chrono::seconds ttl = std::chrono::seconds(300));
        
        /// <summary>
        /// Shutdown and clear the cache
        /// </summary>
        void Shutdown();
        
        /// <summary>
        /// Get the global cache instance
        /// </summary>
        IDomainResolutionCache* Instance();
        
        /// <summary>
        /// Check if cache is initialized
        /// </summary>
        bool IsInitialized();
        
        /// <summary>
        /// Log cache statistics to operation log
        /// </summary>
        void LogStatistics();
        
    } // namespace DomainCache

} // namespace MigrationTool
