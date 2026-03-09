// ============================================================================
// ErrorHandling.cpp - Centralized Error Management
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

#include "../include/ErrorHandling.hpp"
#include "../include/Logging.hpp"
#include <sstream>
#include <iomanip>
#include <iostream>

namespace MigrationTool {

    // ========================================================================
    // Internal Helpers
    // ========================================================================

    static std::wstring GetSystemErrorMessage(DWORD errorCode) {
        LPWSTR msgBuf = nullptr;

        DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER |
                      FORMAT_MESSAGE_FROM_SYSTEM |
                      FORMAT_MESSAGE_IGNORE_INSERTS;

        DWORD size = FormatMessageW(flags, NULL, errorCode,
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            reinterpret_cast<LPWSTR>(&msgBuf), 0, NULL);

        std::wstring msg;
        if (size > 0 && msgBuf) {
            msg = std::wstring(msgBuf, size);
            while (!msg.empty() && (msg.back() == L'\r' || msg.back() == L'\n')) {
                msg.pop_back();
            }
            LocalFree(msgBuf);
        } else {
            std::wstringstream ss;
            ss << L"Error 0x" << std::hex << errorCode;
            msg = ss.str();
        }
        return msg;
    }

    // ========================================================================
    // ErrorHandling Implementation
    // ========================================================================

    std::wstring ErrorHandling::ErrorCodeToString(OwErrorCode code) {
        switch (code) {
        case OwErrorCode::OK:                   return L"OK";
        case OwErrorCode::GENERIC_FAILURE:      return L"GENERIC_FAILURE";
        case OwErrorCode::NOT_ADMIN:            return L"NOT_ADMIN";
        case OwErrorCode::PRIVILEGE_MISSING:    return L"PRIVILEGE_MISSING";
        case OwErrorCode::VSS_NOT_AVAILABLE:    return L"VSS_NOT_AVAILABLE";
        case OwErrorCode::VSS_SNAPSHOT_FAILED:  return L"VSS_SNAPSHOT_FAILED";
        case OwErrorCode::REGISTRY_LOAD_FAILED: return L"REGISTRY_LOAD_FAILED";
        case OwErrorCode::REGISTRY_FIXUP_FAILED:return L"REGISTRY_FIXUP_FAILED";
        case OwErrorCode::FILE_COPY_FAILED:     return L"FILE_COPY_FAILED";
        case OwErrorCode::PATH_INVALID:         return L"PATH_INVALID";
        case OwErrorCode::USER_NOT_FOUND:       return L"USER_NOT_FOUND";
        case OwErrorCode::WIFI_EXPORT_FAILED:   return L"WIFI_EXPORT_FAILED";
        case OwErrorCode::WIFI_IMPORT_FAILED:   return L"WIFI_IMPORT_FAILED";
        case OwErrorCode::CONFIG_INVALID:       return L"CONFIG_INVALID";
        case OwErrorCode::OPERATION_CANCELLED:  return L"OPERATION_CANCELLED";
        case OwErrorCode::ARCHIVE_FAILED:       return L"ARCHIVE_FAILED";
        case OwErrorCode::COMPRESSION_FAILED:   return L"COMPRESSION_FAILED";
        case OwErrorCode::EXTRACTION_FAILED:    return L"EXTRACTION_FAILED";
        case OwErrorCode::DIRECTORY_CREATE_FAILED: return L"DIRECTORY_CREATE_FAILED";
        case OwErrorCode::INTERNAL_EXCEPTION:   return L"INTERNAL_EXCEPTION";
        case OwErrorCode::SYSTEM_ERROR:         return L"SYSTEM_ERROR";
        case OwErrorCode::OPERATION_NOT_SUPPORTED: return L"OPERATION_NOT_SUPPORTED";
        case OwErrorCode::OPERATION_TIMEOUT:    return L"OPERATION_TIMEOUT";
        case OwErrorCode::EXTERNAL_TOOL_ERROR:  return L"EXTERNAL_TOOL_ERROR";
        case OwErrorCode::INVALID_PARAMETER:    return L"INVALID_PARAMETER";
        default:                                return L"UNKNOWN";
        }
    }

    OwError ErrorHandling::MakeError(
        OwErrorCode code,
        const std::wstring& message,
        const std::wstring& module)
    {
        OwError err;
        err.code = code;
        err.message = message;
        err.module = module;
        return err;
    }

    OwError ErrorHandling::FromLastError(
        OwErrorCode mappedCode,
        const std::wstring& module,
        const std::wstring& contextMessage)
    {
        DWORD lastErr = GetLastError();

        OwError err;
        err.code = mappedCode;
        err.module = module;
        err.winError = lastErr;
        err.hResult = HRESULT_FROM_WIN32(lastErr);

        std::wstring sysMsg = GetSystemErrorMessage(lastErr);
        err.message = contextMessage.empty() ? sysMsg : (contextMessage + L": " + sysMsg);

        return err;
    }

    OwError ErrorHandling::FromHResult(
        OwErrorCode mappedCode,
        HRESULT hr,
        const std::wstring& module,
        const std::wstring& contextMessage)
    {
        OwError err;
        err.code = mappedCode;
        err.module = module;
        err.hResult = hr;

        std::wstring sysMsg = GetSystemErrorMessage(static_cast<DWORD>(hr));
        
        std::wstringstream ss;
        if (!contextMessage.empty()) {
            ss << contextMessage << L" (HR: 0x" << std::hex << hr << L")";
        } else {
            ss << sysMsg << L" (HR: 0x" << std::hex << hr << L")";
        }
        err.message = ss.str();

        return err;
    }

    void ErrorHandling::LogError(const OwError& err) {
        std::wstringstream msg;
        msg << L"[" << err.module << L"] "
            << L"[" << ErrorCodeToString(err.code) << L"] "
            << err.message;

        OwLog::Error(msg.str(), L"Error");
    }
    
    void ErrorHandling::DisplayError(const OwError& err) {
        std::wstringstream msg;
        msg << GetUserFriendlyMessage(err.code);
        
        if (!err.message.empty()) {
            msg << L"\n\nDetails: " << err.message;
        }
        
        if (err.winError != 0) {
            msg << L"\n\nSystem Error Code: 0x" << std::hex 
                << std::uppercase << std::setw(8) << std::setfill(L'0') 
                << err.winError;
        }
        
        if (!err.module.empty()) {
            msg << L"\n\nModule: " << err.module;
        }
        
        std::wcerr << L"\n[ERROR] " << msg.str() << std::endl;
        LogError(err);
    }
    
    std::wstring ErrorHandling::GetUserFriendlyMessage(OwErrorCode code) {
        switch (code) {
        case OwErrorCode::OK:
            return L"Operation completed successfully";
        case OwErrorCode::GENERIC_FAILURE:
            return L"An error occurred during the operation";
        case OwErrorCode::NOT_ADMIN:
            return L"Administrator privileges are required for this operation";
        case OwErrorCode::PRIVILEGE_MISSING:
            return L"Required system privileges could not be enabled";
        case OwErrorCode::VSS_NOT_AVAILABLE:
            return L"Volume Shadow Copy Service is not available";
        case OwErrorCode::VSS_SNAPSHOT_FAILED:
            return L"Failed to create volume shadow copy snapshot";
        case OwErrorCode::REGISTRY_LOAD_FAILED:
            return L"Failed to load registry hive";
        case OwErrorCode::REGISTRY_FIXUP_FAILED:
            return L"Failed to update registry paths";
        case OwErrorCode::FILE_COPY_FAILED:
            return L"File copy operation failed";
        case OwErrorCode::PATH_INVALID:
            return L"The specified path is invalid or does not exist";
        case OwErrorCode::USER_NOT_FOUND:
            return L"The specified user account could not be found";
        case OwErrorCode::WIFI_EXPORT_FAILED:
            return L"Failed to export WiFi profiles";
        case OwErrorCode::WIFI_IMPORT_FAILED:
            return L"Failed to import WiFi profiles";
        case OwErrorCode::CONFIG_INVALID:
            return L"Invalid configuration detected";
        case OwErrorCode::OPERATION_CANCELLED:
            return L"Operation was cancelled by user";
        case OwErrorCode::ARCHIVE_FAILED:
            return L"Archive operation failed";
        case OwErrorCode::COMPRESSION_FAILED:
            return L"Compression operation failed";
        case OwErrorCode::EXTRACTION_FAILED:
            return L"Extraction operation failed";
        case OwErrorCode::DIRECTORY_CREATE_FAILED:
            return L"Failed to create directory";
        case OwErrorCode::INTERNAL_EXCEPTION:
            return L"An internal exception occurred";
        case OwErrorCode::SYSTEM_ERROR:
            return L"A system error occurred";
        case OwErrorCode::OPERATION_NOT_SUPPORTED:
            return L"This operation is not supported";
        case OwErrorCode::OPERATION_TIMEOUT:
            return L"Operation timed out";
        case OwErrorCode::EXTERNAL_TOOL_ERROR:
            return L"External tool execution failed";
        case OwErrorCode::INVALID_PARAMETER:
            return L"Invalid parameter provided";
        default:
            return L"An unknown error occurred";
        }
    }

} // namespace MigrationTool
