// ============================================================================
// WifiExporter.cpp - WiFi Profile Export/Import
// OpenWizz Profile Migration Tool
//
// Uses native WLAN API (WlanOpenHandle, WlanEnumInterfaces, WlanGetProfile)
// instead of shelling out to netsh.exe.
//
// Deadlock-safe design:
// - Every blocking WLAN API call is dispatched through WlanCallWithTimeout()
//   which runs the call on a detached std::async and enforces a 5-second
//   deadline via std::future::wait_for.
// - The Wlansvc service state is checked via SCM before any handle is opened.
// - dwNumberOfItems values are capped at a sane maximum (1000) to guard
//   against corrupted memory.
// - Bracketing [DEBUG] logs trace entry/exit of every WLAN API call.
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// ============================================================================

#include "../include/WifiExporter.hpp"
#include "../include/Common.hpp"
#include "../include/Logging.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <memory>
#include <functional>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <atomic>
#include <stdexcept>
#include <windows.h>
#include <wlanapi.h>

#pragma comment(lib, "wlanapi.lib")

namespace fs = std::filesystem;

namespace MigrationTool {

    // ========================================================================
    // Constants
    // ========================================================================

    static constexpr DWORD  WLAN_CLIENT_VERSION  = 2;          // Windows 7+
    static constexpr DWORD  MAX_SANE_ITEMS       = 1000;       // Sanity cap
    static constexpr auto   WLAN_CALL_TIMEOUT    = std::chrono::seconds(5);

    // ========================================================================
    // WlanTimeoutException
    // ========================================================================

    class WlanTimeoutException : public std::runtime_error {
    public:
        explicit WlanTimeoutException(const std::string& apiName)
            : std::runtime_error("WLAN API call timed out: " + apiName) {}
    };

    // ========================================================================
    // RAII Deleters for WLAN API resources
    // ========================================================================

    struct WlanHandleDeleter {
        void operator()(HANDLE h) const noexcept {
            if (!h) return;

            // WlanCloseHandle can deadlock when the WLAN service is busy.
            // Run it on a detached thread with a timeout so the caller is
            // never stuck indefinitely.
            struct CloseState {
                std::mutex mtx;
                std::condition_variable cv;
                std::atomic<bool> done{false};
            };
            auto state = std::make_shared<CloseState>();

            std::thread closer([h, state]() {
                WlanCloseHandle(h, nullptr);
                state->done.store(true, std::memory_order_release);
                state->cv.notify_one();
            });
            closer.detach();

            std::unique_lock<std::mutex> lock(state->mtx);
            if (!state->cv.wait_for(lock, WLAN_CALL_TIMEOUT,
                    [&state] { return state->done.load(std::memory_order_acquire); })) {
                OwLog::Warn(L"[WLAN-API] WlanCloseHandle timed out - handle leaked", L"WiFi");
            }
        }
    };
    using ScopedWlanHandle = std::unique_ptr<void, WlanHandleDeleter>;

    struct WlanMemoryDeleter {
        void operator()(void* p) const noexcept {
            if (p) WlanFreeMemory(p);
        }
    };
    template<typename T>
    using WlanPtr = std::unique_ptr<T, WlanMemoryDeleter>;

    // ========================================================================
    // Timeout wrapper – runs any callable on a DETACHED worker thread and
    //                    enforces a deadline.  Throws WlanTimeoutException
    //                    on expiry.
    //
    // CRITICAL: We use std::thread (detached) + condition_variable instead
    // of std::async because std::async's std::future destructor BLOCKS
    // until the task completes — defeating the timeout entirely when a
    // WLAN API call is deadlocked.
    // ========================================================================

    template<typename Fn>
    static auto WlanCallWithTimeout(const char* apiName, Fn&& fn)
        -> decltype(fn())
    {
        using ResultT = decltype(fn());

        OwLog::Debug(L"[WLAN-API] >> Entering " +
                     std::wstring(apiName, apiName + strlen(apiName)), L"WiFi");

        // Shared state on the heap so it outlives both threads if orphaned.
        struct SharedState {
            std::mutex mtx;
            std::condition_variable cv;
            bool finished = false;
            ResultT result{};
            std::exception_ptr error;
        };
        auto state = std::make_shared<SharedState>();

        // Copy the callable so the detached thread owns it.
        auto funcCopy = std::function<ResultT()>(std::forward<Fn>(fn));

        std::thread worker([state, funcCopy = std::move(funcCopy)]() {
            try {
                ResultT r = funcCopy();
                {
                    std::lock_guard<std::mutex> lock(state->mtx);
                    state->result = r;
                    state->finished = true;
                }
            } catch (...) {
                std::lock_guard<std::mutex> lock(state->mtx);
                state->error = std::current_exception();
                state->finished = true;
            }
            state->cv.notify_one();
        });
        worker.detach();

        // Wait with timeout
        {
            std::unique_lock<std::mutex> lock(state->mtx);
            bool completed = state->cv.wait_for(lock, WLAN_CALL_TIMEOUT,
                [&state] { return state->finished; });

            if (!completed) {
                OwLog::Error(L"[WLAN-API] !! TIMEOUT in " +
                             std::wstring(apiName, apiName + strlen(apiName)), L"WiFi");
                throw WlanTimeoutException(apiName);
            }

            if (state->error) {
                std::rethrow_exception(state->error);
            }

            OwLog::Debug(L"[WLAN-API] << Exiting  " +
                         std::wstring(apiName, apiName + strlen(apiName)), L"WiFi");
            return state->result;
        }
    }

    // ========================================================================
    // Service-state validation via SCM
    // ========================================================================

    static bool IsWlanServiceRunning() {
        SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (!hSCM) {
            OwLog::Debug(L"[WLAN-SVC] Cannot open SCM", L"WiFi");
            return false;
        }

        SC_HANDLE hSvc = OpenServiceW(hSCM, L"Wlansvc", SERVICE_QUERY_STATUS);
        if (!hSvc) {
            CloseServiceHandle(hSCM);
            OwLog::Debug(L"[WLAN-SVC] Wlansvc service not found", L"WiFi");
            return false;
        }

        SERVICE_STATUS status{};
        BOOL ok = QueryServiceStatus(hSvc, &status);
        CloseServiceHandle(hSvc);
        CloseServiceHandle(hSCM);

        if (!ok) {
            OwLog::Debug(L"[WLAN-SVC] QueryServiceStatus failed", L"WiFi");
            return false;
        }

        bool running = (status.dwCurrentState == SERVICE_RUNNING);
        OwLog::Debug(running ? L"[WLAN-SVC] Wlansvc is RUNNING"
                             : L"[WLAN-SVC] Wlansvc is NOT running", L"WiFi");
        return running;
    }

    // ========================================================================
    // Clamped item count – guards against corrupted dwNumberOfItems
    // ========================================================================

    static DWORD SafeItemCount(DWORD raw, const wchar_t* context) {
        if (raw > MAX_SANE_ITEMS) {
            OwLog::Warn(std::wstring(L"[WLAN-SANITY] ") + context +
                        L" returned " + std::to_wstring(raw) +
                        L" items (capped to " + std::to_wstring(MAX_SANE_ITEMS) + L")",
                        L"WiFi");
            return MAX_SANE_ITEMS;
        }
        return raw;
    }

    // ========================================================================
    // Helper: Open WLAN client handle with timeout + service pre-check
    // ========================================================================

    static ScopedWlanHandle OpenWlanClientSafe() {
        if (!IsWlanServiceRunning()) {
            OwLog::Error(L"[WLAN] Wlansvc not running – cannot open handle", L"WiFi");
            return {};
        }

        try {
            DWORD negotiatedVersion = 0;
            HANDLE rawHandle = nullptr;
            DWORD rc = WlanCallWithTimeout("WlanOpenHandle", [&]() {
                return WlanOpenHandle(WLAN_CLIENT_VERSION, nullptr,
                                     &negotiatedVersion, &rawHandle);
            });
            if (rc != ERROR_SUCCESS || !rawHandle) {
                OwLog::Error(L"[WLAN] WlanOpenHandle failed, rc=" +
                             std::to_wstring(rc), L"WiFi");
                return {};
            }
            OwLog::Debug(L"[WLAN] Handle opened, negotiated v" +
                         std::to_wstring(negotiatedVersion), L"WiFi");
            return ScopedWlanHandle{ rawHandle };
        }
        catch (const WlanTimeoutException&) {
            return {};
        }
    }

    // ========================================================================
    // Helper: Extract SSID from XML content
    // ========================================================================

    static std::wstring ExtractSsidFromXml(const fs::path& xmlFilePath) {
        try {
            std::ifstream file(xmlFilePath);
            if (!file.is_open()) return L"";

            std::stringstream buffer;
            buffer << file.rdbuf();
            std::string content = buffer.str();

            std::string startTag = "<name>";
            std::string endTag = "</name>";

            size_t startPos = content.find(startTag);
            if (startPos != std::string::npos) {
                startPos += startTag.length();
                size_t endPos = content.find(endTag, startPos);
                if (endPos != std::string::npos) {
                    std::string ssid = content.substr(startPos, endPos - startPos);
                    return std::wstring(ssid.begin(), ssid.end());
                }
            }
        } catch (...) {}

        return L"Unknown";
    }

    // ========================================================================
    // Helper: Check if WiFi profile already exists (timeout-safe)
    // ========================================================================

    static bool WifiProfileExists(const std::wstring& ssid) {
        if (ssid.empty() || ssid == L"Unknown") {
            return false;
        }

        auto hClient = OpenWlanClientSafe();
        if (!hClient) return false;

        try {
            PWLAN_INTERFACE_INFO_LIST pIfList = nullptr;
            DWORD rc = WlanCallWithTimeout("WlanEnumInterfaces", [&]() {
                return WlanEnumInterfaces(hClient.get(), nullptr, &pIfList);
            });
            if (rc != ERROR_SUCCESS || !pIfList) return false;
            WlanPtr<WLAN_INTERFACE_INFO_LIST> ifGuard(pIfList);

            DWORD ifCount = SafeItemCount(pIfList->dwNumberOfItems, L"WlanEnumInterfaces");

            for (DWORD i = 0; i < ifCount; ++i) {
                LPWSTR pXml = nullptr;
                DWORD flags = 0;
                DWORD access = 0;
                DWORD res = WlanCallWithTimeout("WlanGetProfile(exists)", [&]() {
                    return WlanGetProfile(hClient.get(),
                        &pIfList->InterfaceInfo[i].InterfaceGuid,
                        ssid.c_str(), nullptr, &pXml, &flags, &access);
                });

                if (pXml) WlanFreeMemory(pXml);
                if (res == ERROR_SUCCESS) return true;
            }
        }
        catch (const WlanTimeoutException&) { /* treat as "not found" */ }

        return false;
    }

    // ========================================================================
    // WifiExporter::ExportAllProfiles  (timeout-safe, service-validated)
    // ========================================================================

    WifiExportResult WifiExporter::ExportAllProfiles(
        const std::wstring& destinationFolder,
        const WifiExportOptions& options)
    {
        WifiExportResult result;

        if (options.dryRun) {
            OwLog::Info(L"[DRY RUN] Would export WiFi profiles to: " +
                        destinationFolder, L"WiFi");
            result.success = true;
            result.message = L"Dry run completed";
            return result;
        }

        // ---- service pre-check ----
        if (!IsWlanServiceRunning()) {
            result.message = L"Wlansvc service is not running";
            OwLog::Error(result.message, L"WiFi");
            return result;
        }

        // ---- destination folder ----
        try {
            fs::create_directories(destinationFolder);
        } catch (const std::exception& e) {
            result.message = L"Failed to create destination: " +
                std::wstring(e.what(), e.what() + strlen(e.what()));
            return result;
        }

        // ---- open handle ----
        auto hClient = OpenWlanClientSafe();
        if (!hClient) {
            result.message = L"Failed to open WLAN client handle";
            OwLog::Error(result.message, L"WiFi");
            return result;
        }

        try {
            // ---- enumerate interfaces ----
            PWLAN_INTERFACE_INFO_LIST pIfList = nullptr;
            DWORD dwResult = WlanCallWithTimeout("WlanEnumInterfaces", [&]() {
                return WlanEnumInterfaces(hClient.get(), nullptr, &pIfList);
            });
            if (dwResult != ERROR_SUCCESS || !pIfList) {
                result.message = L"Failed to enumerate WLAN interfaces";
                OwLog::Error(result.message, L"WiFi");
                return result;
            }
            WlanPtr<WLAN_INTERFACE_INFO_LIST> ifListGuard(pIfList);

            DWORD ifCount = SafeItemCount(pIfList->dwNumberOfItems,
                                          L"WlanEnumInterfaces");
            if (ifCount == 0) {
                result.success = true;
                result.message = L"No WLAN interfaces found";
                OwLog::Info(result.message, L"WiFi");
                return result;
            }

            // ---- iterate interfaces ----
            for (DWORD ifIdx = 0; ifIdx < ifCount; ++ifIdx) {
                const auto& ifInfo = pIfList->InterfaceInfo[ifIdx];

                OwLog::Debug(L"[WLAN] Querying profiles for interface " +
                             std::to_wstring(ifIdx), L"WiFi");

                PWLAN_PROFILE_INFO_LIST pProfileList = nullptr;
                dwResult = WlanCallWithTimeout("WlanGetProfileList", [&]() {
                    return WlanGetProfileList(hClient.get(),
                        &ifInfo.InterfaceGuid, nullptr, &pProfileList);
                });
                if (dwResult != ERROR_SUCCESS || !pProfileList) {
                    OwLog::Warn(L"[WLAN] WlanGetProfileList failed on iface " +
                                std::to_wstring(ifIdx) + L", rc=" +
                                std::to_wstring(dwResult), L"WiFi");
                    continue;
                }
                WlanPtr<WLAN_PROFILE_INFO_LIST> profileListGuard(pProfileList);

                DWORD profCount = SafeItemCount(pProfileList->dwNumberOfItems,
                                                L"WlanGetProfileList");

                for (DWORD profIdx = 0; profIdx < profCount; ++profIdx) {
                    const auto& profInfo = pProfileList->ProfileInfo[profIdx];
                    std::wstring profileName = profInfo.strProfileName;

                    OwLog::Debug(L"[WLAN] Getting XML for profile: " +
                                 profileName, L"WiFi");

                    LPWSTR pProfileXml = nullptr;
                    DWORD flags = options.includeKeysClear
                                  ? WLAN_PROFILE_GET_PLAINTEXT_KEY : 0;
                    DWORD access = 0;

                    dwResult = WlanCallWithTimeout("WlanGetProfile", [&]() {
                        return WlanGetProfile(hClient.get(),
                            &ifInfo.InterfaceGuid,
                            profileName.c_str(), nullptr,
                            &pProfileXml, &flags, &access);
                    });

                    if (dwResult != ERROR_SUCCESS || !pProfileXml) {
                        OwLog::Warn(L"Failed to get profile: " + profileName +
                                    L" rc=" + std::to_wstring(dwResult), L"WiFi");
                        if (pProfileXml) WlanFreeMemory(pProfileXml);
                        continue;
                    }
                    WlanPtr<wchar_t> xmlGuard(pProfileXml);

                    // Sanitise filename
                    std::wstring safeFileName = profileName;
                    for (auto& ch : safeFileName) {
                        if (ch == L'\\' || ch == L'/' || ch == L':' ||
                            ch == L'*'  || ch == L'?' || ch == L'"' ||
                            ch == L'<'  || ch == L'>' || ch == L'|') {
                            ch = L'_';
                        }
                    }

                    fs::path xmlPath = fs::path(destinationFolder) /
                                       (L"WiFi-" + safeFileName + L".xml");
                    try {
                        std::wofstream outFile(xmlPath);
                        if (outFile.is_open()) {
                            outFile << pProfileXml;
                            outFile.close();
                            result.exportedFiles.push_back(xmlPath.wstring());
                            OwLog::Debug(L"Exported: " + profileName, L"WiFi");
                        } else {
                            OwLog::Warn(L"Failed to write profile file: " +
                                        xmlPath.wstring(), L"WiFi");
                        }
                    } catch (const std::exception& e) {
                        OwLog::Warn(L"Error writing profile " + profileName +
                            L": " + std::wstring(e.what(),
                                                 e.what() + strlen(e.what())),
                            L"WiFi");
                    }
                }
            }
        }
        catch (const WlanTimeoutException& ex) {
            result.message = L"WLAN API timeout: " +
                std::wstring(ex.what(), ex.what() + strlen(ex.what()));
            OwLog::Error(result.message, L"WiFi");
            return result;
        }

        if (options.includeKeysClear) {
            OwLog::Warn(L"Exported WiFi passwords in clear text", L"WiFi");
        }

        result.success = true;
        result.message = result.exportedFiles.empty()
            ? L"No WiFi profiles found"
            : L"Exported " + std::to_wstring(result.exportedFiles.size()) +
              L" profile(s)";

        return result;
    }

    // ========================================================================
    // WifiExporter::ImportProfilesFromFolder  (timeout-safe)
    // ========================================================================

    WifiImportResult WifiExporter::ImportProfilesFromFolder(
        const std::wstring& sourceFolder,
        const WifiImportOptions& options)
    {
        WifiImportResult result;
        int successCount = 0;
        int failCount    = 0;
        int skippedCount = 0;

        if (!fs::exists(sourceFolder)) {
            result.message = L"Source folder not found";
            return result;
        }

        // ---- service pre-check ----
        if (!IsWlanServiceRunning()) {
            result.message = L"Wlansvc service is not running";
            OwLog::Error(result.message, L"WiFi");
            return result;
        }

        auto hClient = OpenWlanClientSafe();
        if (!hClient) {
            result.message = L"Failed to open WLAN client handle";
            return result;
        }

        try {
            PWLAN_INTERFACE_INFO_LIST pIfList = nullptr;
            DWORD rc = WlanCallWithTimeout("WlanEnumInterfaces", [&]() {
                return WlanEnumInterfaces(hClient.get(), nullptr, &pIfList);
            });
            if (rc != ERROR_SUCCESS || !pIfList) {
                result.message = L"No WLAN interfaces available for import";
                return result;
            }
            WlanPtr<WLAN_INTERFACE_INFO_LIST> ifListGuard(pIfList);

            DWORD ifCount = SafeItemCount(pIfList->dwNumberOfItems,
                                          L"WlanEnumInterfaces");
            if (ifCount == 0) {
                result.message = L"No WLAN interfaces found";
                return result;
            }

            const GUID& ifGuid = pIfList->InterfaceInfo[0].InterfaceGuid;

            for (const auto& entry : fs::directory_iterator(sourceFolder)) {
                if (entry.path().extension() != L".xml") continue;

                std::wstring xmlPath = entry.path().wstring();
                std::wstring ssid    = ExtractSsidFromXml(entry.path());

                // Skip if profile already exists
                if (WifiProfileExists(ssid)) {
                    OwLog::Info(L"WiFi profile already exists, skipping: " +
                                ssid, L"WiFi");
                    skippedCount++;
                    result.importedSsids.push_back(ssid +
                        L" (skipped - already exists)");
                    continue;
                }

                if (options.dryRun) {
                    OwLog::Info(L"[DRY RUN] Would import: " + ssid, L"WiFi");
                    result.importedSsids.push_back(ssid);
                    successCount++;
                    continue;
                }

                // Read XML content
                std::wifstream inFile(xmlPath);
                if (!inFile.is_open()) {
                    failCount++;
                    OwLog::Warn(L"Failed to read: " + xmlPath, L"WiFi");
                    continue;
                }

                std::wstringstream wss;
                wss << inFile.rdbuf();
                std::wstring xmlContent = wss.str();
                inFile.close();

                if (xmlContent.empty()) {
                    failCount++;
                    OwLog::Warn(L"Empty profile XML: " + xmlPath, L"WiFi");
                    continue;
                }

                DWORD reasonCode = 0;
                OwLog::Debug(L"[WLAN-API] >> WlanSetProfile: " + ssid, L"WiFi");
                DWORD dwResult = WlanCallWithTimeout("WlanSetProfile", [&]() {
                    return WlanSetProfile(hClient.get(), &ifGuid, 0,
                        xmlContent.c_str(), nullptr, TRUE, nullptr,
                        &reasonCode);
                });
                OwLog::Debug(L"[WLAN-API] << WlanSetProfile: rc=" +
                             std::to_wstring(dwResult), L"WiFi");

                if (dwResult == ERROR_SUCCESS) {
                    result.importedSsids.push_back(ssid);
                    successCount++;
                    OwLog::Debug(L"Imported: " + ssid, L"WiFi");
                } else {
                    failCount++;
                    OwLog::Warn(L"Failed to import: " + ssid +
                        L" (error=" + std::to_wstring(dwResult) +
                        L", reason=" + std::to_wstring(reasonCode) + L")",
                        L"WiFi");
                }
            }
        }
        catch (const WlanTimeoutException& ex) {
            result.message = L"WLAN API timeout during import: " +
                std::wstring(ex.what(), ex.what() + strlen(ex.what()));
            OwLog::Error(result.message, L"WiFi");
            return result;
        }
        catch (const std::exception& e) {
            result.message = L"Import error: " +
                std::wstring(e.what(), e.what() + strlen(e.what()));
            return result;
        }

        result.success = (failCount == 0);
        result.message = L"Imported: " + std::to_wstring(successCount);
        if (skippedCount > 0) {
            result.message += L", Skipped (already exists): " +
                              std::to_wstring(skippedCount);
        }
        if (failCount > 0) {
            result.message += L", Failed: " + std::to_wstring(failCount);
        }

        return result;
    }

} // namespace MigrationTool
