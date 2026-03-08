// ============================================================================
// DomainResolutionCache.cpp - Cached Domain/SID Resolution Implementation
// OpenWizz Profile Migration Tool
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../include/DomainResolutionCache.hpp"
#include "../include/Logging.hpp"
#include "../include/OperationLogger.hpp"
#include <sddl.h>
#include <lm.h>
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <cwctype>

#pragma comment(lib, "netapi32.lib")

namespace MigrationTool {

    // =========================================================================
    // DomainResolutionCache Implementation
    // =========================================================================

    DomainResolutionCache::DomainResolutionCache(std::chrono::seconds ttl)
        : m_ttl(ttl)
        , m_stats{}
    {
        // Get computer name once for domain comparison
        wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1] = {0};
        DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
        if (GetComputerNameW(computerName, &size)) {
            m_computerName = computerName;
        }
        
        OwLog::Debug(L"DomainResolutionCache initialized with TTL=" + 
            std::to_wstring(m_ttl.count()) + L"s", L"DomainCache");
    }

    CachedAccountInfo DomainResolutionCache::ResolveAccount(
        const std::wstring& sidStr,
        const std::wstring& profilePath)
    {
        if (sidStr.empty()) {
            CachedAccountInfo empty;
            empty.lookupSucceeded = false;
            return empty;
        }

        std::lock_guard<std::mutex> lock(m_mutex);
        m_stats.totalLookups++;

        // Check cache first
        auto it = m_cache.find(sidStr);
        if (it != m_cache.end()) {
            if (!it->second.IsExpired(m_ttl)) {
                m_stats.cacheHits++;
                LogCacheOperation(L"CACHE_HIT", sidStr, it->second.username);
                return it->second;
            }
            // Entry expired, remove it
            m_cache.erase(it);
        }

        m_stats.cacheMisses++;
        
        // Perform actual lookup
        CachedAccountInfo result = PerformLookup(sidStr);
        
        // If lookup failed, try fallback extraction from path
        if (!result.lookupSucceeded && !profilePath.empty()) {
            std::wstring fallbackName = ExtractUsernameFromPath(profilePath);
            if (!fallbackName.empty()) {
                result.username = fallbackName;
                result.domain = L"";
                result.isDomainAccount = false;
                m_stats.fallbackExtractions++;
                LogCacheOperation(L"FALLBACK", sidStr, fallbackName);
            }
        }
        
        // Cache the result (even failures, to avoid repeated failed lookups)
        result.cachedAt = std::chrono::steady_clock::now();
        m_cache[sidStr] = result;
        
        return result;
    }

    CachedAccountInfo DomainResolutionCache::PerformLookup(const std::wstring& sidStr) {
        CachedAccountInfo result;
        result.lookupSucceeded = false;
        result.cachedAt = std::chrono::steady_clock::now();

        // Convert string to SID
        PSID pSid = nullptr;
        if (!ConvertStringSidToSidW(sidStr.c_str(), &pSid)) {
            result.lastError = GetLastError();
            LogCacheOperation(L"SID_CONVERT_FAIL", sidStr, 
                L"Error: " + std::to_wstring(result.lastError));
            return result;
        }

        // RAII cleanup for SID
        struct SidDeleter {
            void operator()(PSID p) { if (p) LocalFree(p); }
        };
        std::unique_ptr<void, SidDeleter> scopedSid(pSid);

        WCHAR nameBuf[256] = {0};
        DWORD cchName = 256;
        WCHAR domainBuf[256] = {0};
        DWORD cchDomain = 256;
        SID_NAME_USE sidUse;

        if (LookupAccountSidW(nullptr, pSid, nameBuf, &cchName, 
                              domainBuf, &cchDomain, &sidUse)) {
            result.username = nameBuf;
            result.domain = domainBuf;
            result.isDomainAccount = DetermineIsDomainAccount(result.domain);
            result.lookupSucceeded = true;
            result.lastError = 0;
            
            LogCacheOperation(L"LOOKUP_OK", sidStr, 
                result.domain + L"\\" + result.username);
        } else {
            result.lastError = GetLastError();
            m_stats.lookupFailures++;
            
            // Check if this is a DC unreachable error
            if (IsDcUnreachableError(result.lastError)) {
                m_stats.dcUnreachableErrors++;
                LogCacheOperation(L"DC_UNREACHABLE", sidStr, 
                    L"Error: " + std::to_wstring(result.lastError));
                
                // Log detailed error for diagnostics
                auto* logger = OpLogger::Import();
                if (logger) {
                    std::wstringstream ss;
                    ss << L"LookupAccountSidW failed - DC unreachable\n"
                       << L"    SID: " << sidStr << L"\n"
                       << L"    Error: " << result.lastError << L"\n"
                       << L"    This may indicate:\n"
                       << L"    - Domain Controller not reachable\n"
                       << L"    - Network connectivity issues\n"
                       << L"    - Orphaned domain account";
                    logger->Warn(ss.str(), L"DomainCache");
                }
            } else {
                LogCacheOperation(L"LOOKUP_FAIL", sidStr, 
                    L"Error: " + std::to_wstring(result.lastError));
            }
        }

        return result;
    }

    std::wstring DomainResolutionCache::ExtractUsernameFromPath(const std::wstring& path) {
        if (path.empty()) return L"";
        
        try {
            std::filesystem::path p(path);
            std::wstring filename = p.filename().wstring();
            
            // Handle paths like C:\Users\username
            if (!filename.empty() && filename != L"Users") {
                // Remove any domain prefix (DOMAIN.username -> username)
                size_t dotPos = filename.find(L'.');
                if (dotPos != std::wstring::npos && dotPos > 0) {
                    // Check if prefix looks like a domain name (all uppercase)
                    std::wstring prefix = filename.substr(0, dotPos);
                    bool allUpper = true;
                    for (wchar_t c : prefix) {
                        if (std::iswalpha(c) && !std::iswupper(c)) {
                            allUpper = false;
                            break;
                        }
                    }
                    if (allUpper && prefix.length() >= 2) {
                        return filename.substr(dotPos + 1);
                    }
                }
                return filename;
            }
        } catch (...) {}
        
        return L"";
    }

    bool DomainResolutionCache::IsDcUnreachableError(DWORD errorCode) {
        // Common errors when DC is unreachable
        switch (errorCode) {
            case ERROR_NONE_MAPPED:          // 1332 - No mapping between account names and SIDs
            case RPC_S_SERVER_UNAVAILABLE:   // 1722 - RPC server unavailable
            case ERROR_NETWORK_UNREACHABLE:  // 1231 - Network unreachable
            case ERROR_HOST_UNREACHABLE:     // 1232 - Host unreachable
            case ERROR_NO_SUCH_DOMAIN:       // 1355 - Domain not found
            case ERROR_DOMAIN_CONTROLLER_NOT_FOUND: // 1908 - DC not found
            case 8585:                       // ERROR_DS_SERVER_DOWN - Directory server down
            case ERROR_TIMEOUT:              // 1460 - Timeout
            case 2453:                       // NERR_DCNotFound - DC not found
                return true;
            default:
                return false;
        }
    }

    bool DomainResolutionCache::DetermineIsDomainAccount(const std::wstring& domain) {
        if (domain.empty()) return false;
        
        // Local accounts have domain = computer name
        if (_wcsicmp(domain.c_str(), m_computerName.c_str()) == 0) {
            return false;
        }
        
        // Well-known local domains
        if (domain == L"NT AUTHORITY" || 
            domain == L"BUILTIN" ||
            domain == L"NT SERVICE") {
            return false;
        }
        
        return true;
    }

    void DomainResolutionCache::LogCacheOperation(
        const std::wstring& operation,
        const std::wstring& sidStr,
        const std::wstring& details)
    {
        // Truncate SID for readability
        std::wstring shortSid = sidStr.length() > 30 ? 
            sidStr.substr(0, 15) + L"..." + sidStr.substr(sidStr.length() - 12) : 
            sidStr;
        
        OwLog::Debug(L"[DomainCache] " + operation + L": " + shortSid + 
            L" -> " + details, L"DomainCache");
    }

    void DomainResolutionCache::ClearCache() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_cache.clear();
        OwLog::Debug(L"DomainResolutionCache cleared", L"DomainCache");
    }

    CacheStatistics DomainResolutionCache::GetStatistics() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_stats;
    }

    size_t DomainResolutionCache::GetCacheSize() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_cache.size();
    }

    void DomainResolutionCache::SetTTL(std::chrono::seconds ttl) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_ttl = ttl;
    }

    // =========================================================================
    // Global Cache Singleton
    // =========================================================================

    namespace DomainCache {
        
        static std::unique_ptr<DomainResolutionCache> g_cache;
        static std::mutex g_initMutex;
        static bool g_initialized = false;

        void Initialize(std::chrono::seconds ttl) {
            std::lock_guard<std::mutex> lock(g_initMutex);
            if (g_initialized) return;
            
            g_cache = std::make_unique<DomainResolutionCache>(ttl);
            g_initialized = true;
            
            OwLog::Info(L"Domain resolution cache initialized (TTL=" + 
                std::to_wstring(ttl.count()) + L"s)", L"DomainCache");
        }

        void Shutdown() {
            std::lock_guard<std::mutex> lock(g_initMutex);
            if (!g_initialized) return;
            
            // Log final statistics
            if (g_cache) {
                LogStatistics();
                g_cache.reset();
            }
            
            g_initialized = false;
            OwLog::Info(L"Domain resolution cache shutdown", L"DomainCache");
        }

        IDomainResolutionCache* Instance() {
            return g_cache.get();
        }

        bool IsInitialized() {
            return g_initialized && g_cache != nullptr;
        }

        void LogStatistics() {
            if (!g_cache) return;
            
            CacheStatistics stats = g_cache->GetStatistics();
            
            std::wstringstream ss;
            ss << L"Domain Cache Statistics:\n"
               << L"  Total lookups: " << stats.totalLookups << L"\n"
               << L"  Cache hits: " << stats.cacheHits << L"\n"
               << L"  Cache misses: " << stats.cacheMisses << L"\n"
               << L"  Hit rate: " << std::fixed << std::setprecision(1) 
               << stats.GetHitRate() << L"%\n"
               << L"  Lookup failures: " << stats.lookupFailures << L"\n"
               << L"  DC unreachable: " << stats.dcUnreachableErrors << L"\n"
               << L"  Fallback extractions: " << stats.fallbackExtractions << L"\n"
               << L"  Current cache size: " << g_cache->GetCacheSize();
            
            OwLog::Info(ss.str(), L"DomainCache");
            
            // Also log to import log for diagnostics
            auto* logger = OpLogger::Import();
            if (logger) {
                logger->Info(ss.str(), L"DomainCache");
            }
        }
        
    } // namespace DomainCache

} // namespace MigrationTool
