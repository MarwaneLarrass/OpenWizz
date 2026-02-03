// ============================================================================
// WifiExporter.cpp - WiFi Profile Export/Import
// OpenWizz Profile Migration Tool
// ============================================================================

#include "../header/WifiExporter.hpp"
#include "../header/Common.hpp"
#include "../header/Logging.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <windows.h>

namespace fs = std::filesystem;

namespace MigrationTool {

    // ========================================================================
    // RAII Handle Wrapper
    // ========================================================================

    class ScopedHandle {
    public:
        explicit ScopedHandle(HANDLE h = INVALID_HANDLE_VALUE) : m_handle(h) {}
        ~ScopedHandle() {
            if (m_handle != INVALID_HANDLE_VALUE && m_handle != NULL) {
                CloseHandle(m_handle);
            }
        }
        ScopedHandle(const ScopedHandle&) = delete;
        ScopedHandle& operator=(const ScopedHandle&) = delete;
        HANDLE get() const { return m_handle; }
    private:
        HANDLE m_handle;
    };

    // ========================================================================
    // Helper Functions
    // ========================================================================

    static bool ExecuteNetshCommand(const std::wstring& commandArgs, bool dryRun) {
        std::wstring fullCmd = L"netsh.exe " + commandArgs;

        if (dryRun) {
            OwLog::Info(L"[DRY RUN] " + fullCmd, L"WiFi");
            return true;
        }

        STARTUPINFOW si = { sizeof(si) };
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;

        PROCESS_INFORMATION pi = {};
        std::vector<wchar_t> cmdBuf(fullCmd.begin(), fullCmd.end());
        cmdBuf.push_back(0);

        if (!CreateProcessW(NULL, cmdBuf.data(), NULL, NULL, FALSE,
            CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            OwLog::Error(L"Failed to execute: " + fullCmd, L"WiFi");
            return false;
        }

        ScopedHandle hProcess(pi.hProcess);
        ScopedHandle hThread(pi.hThread);

        DWORD waitResult = WaitForSingleObject(pi.hProcess, 30000);

        if (waitResult == WAIT_TIMEOUT) {
            OwLog::Error(L"Command timeout: " + fullCmd, L"WiFi");
            TerminateProcess(pi.hProcess, 1);
            return false;
        }

        DWORD exitCode = 0;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        return exitCode == 0;
    }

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
    // NEW: Check if WiFi profile already exists
    // ========================================================================
    
    static bool WifiProfileExists(const std::wstring& ssid) {
        if (ssid.empty() || ssid == L"Unknown") {
            return false;
        }

        // Use netsh to check if profile exists
        std::wstring checkCmd = L"wlan show profile name=\"" + ssid + L"\"";
        
        STARTUPINFOW si = { sizeof(si) };
        si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
        si.wShowWindow = SW_HIDE;

        // Create pipe to capture output
        SECURITY_ATTRIBUTES sa = { sizeof(SECURITY_ATTRIBUTES), NULL, TRUE };
        HANDLE hReadPipe, hWritePipe;
        if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
            return false;
        }

        si.hStdOutput = hWritePipe;
        si.hStdError = hWritePipe;

        PROCESS_INFORMATION pi = {};
        std::wstring fullCmd = L"netsh.exe " + checkCmd;
        std::vector<wchar_t> cmdBuf(fullCmd.begin(), fullCmd.end());
        cmdBuf.push_back(0);

        if (!CreateProcessW(NULL, cmdBuf.data(), NULL, NULL, TRUE,
            CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            CloseHandle(hReadPipe);
            CloseHandle(hWritePipe);
            return false;
        }

        ScopedHandle hProcess(pi.hProcess);
        ScopedHandle hThread(pi.hThread);
        CloseHandle(hWritePipe);

        // Wait for command to complete
        WaitForSingleObject(pi.hProcess, 5000);

        DWORD exitCode = 0;
        GetExitCodeProcess(pi.hProcess, &exitCode);

        CloseHandle(hReadPipe);

        // Exit code 0 means profile exists
        return (exitCode == 0);
    }

    // ========================================================================
    // WifiExporter Implementation
    // ========================================================================

    WifiExportResult WifiExporter::ExportAllProfiles(
        const std::wstring& destinationFolder,
        const WifiExportOptions& options)
    {
        WifiExportResult result;

        // Create destination folder
        if (!options.dryRun) {
            try {
                fs::create_directories(destinationFolder);
            } catch (const std::exception& e) {
                result.message = L"Failed to create destination: " + 
                    std::wstring(e.what(), e.what() + strlen(e.what()));
                return result;
            }
        }

        // Build netsh command
        std::wstring args = L"wlan export profile folder=\"" + destinationFolder + L"\"";

        if (options.includeKeysClear) {
            args += L" key=clear";
            OwLog::Warn(L"Exporting WiFi passwords in clear text", L"WiFi");
        }

        // Execute
        if (!ExecuteNetshCommand(args, options.dryRun)) {
            result.message = L"Netsh command failed";
            return result;
        }

        // Scan exported files
        if (!options.dryRun) {
            try {
                for (const auto& entry : fs::directory_iterator(destinationFolder)) {
                    if (entry.path().extension() == L".xml") {
                        result.exportedFiles.push_back(entry.path().wstring());
                        std::wstring ssid = ExtractSsidFromXml(entry.path());
                        OwLog::Debug(L"Exported: " + ssid, L"WiFi");
                    }
                }
            } catch (const std::exception& e) {
                result.message = L"Error scanning files: " + 
                    std::wstring(e.what(), e.what() + strlen(e.what()));
                return result;
            }
        }

        result.success = true;
        result.message = result.exportedFiles.empty() 
            ? L"No WiFi profiles found" 
            : L"Exported " + std::to_wstring(result.exportedFiles.size()) + L" profile(s)";

        return result;
    }

    WifiImportResult WifiExporter::ImportProfilesFromFolder(
        const std::wstring& sourceFolder,
        const WifiImportOptions& options)
    {
        WifiImportResult result;
        int successCount = 0;
        int failCount = 0;
        int skippedCount = 0;

        if (!fs::exists(sourceFolder)) {
            result.message = L"Source folder not found";
            return result;
        }

        try {
            for (const auto& entry : fs::directory_iterator(sourceFolder)) {
                if (entry.path().extension() == L".xml") {
                    std::wstring xmlPath = entry.path().wstring();
                    std::wstring ssid = ExtractSsidFromXml(entry.path());
                    
                    // CHECK: Skip if profile already exists
                    if (WifiProfileExists(ssid)) {
                        OwLog::Info(L"WiFi profile already exists, skipping: " + ssid, L"WiFi");
                        skippedCount++;
                        result.importedSsids.push_back(ssid + L" (skipped - already exists)");
                        continue;
                    }
                    
                    std::wstring args = L"wlan add profile filename=\"" + xmlPath + L"\"";

                    if (ExecuteNetshCommand(args, options.dryRun)) {
                        result.importedSsids.push_back(ssid);
                        successCount++;
                        OwLog::Debug(L"Imported: " + ssid, L"WiFi");
                    } else {
                        failCount++;
                        OwLog::Warn(L"Failed to import: " + ssid, L"WiFi");
                    }
                }
            }
        } catch (const std::exception& e) {
            result.message = L"Import error: " + 
                std::wstring(e.what(), e.what() + strlen(e.what()));
            return result;
        }

        result.success = (failCount == 0);
        result.message = L"Imported: " + std::to_wstring(successCount);
        if (skippedCount > 0) {
            result.message += L", Skipped (already exists): " + std::to_wstring(skippedCount);
        }
        if (failCount > 0) {
            result.message += L", Failed: " + std::to_wstring(failCount);
        }

        return result;
    }

} // namespace MigrationTool
