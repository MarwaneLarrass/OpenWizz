/*
    Copyright (C) 2026 Sartome

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/


namespace OpenWizz.UI.Models;

/// <summary>
/// Error codes matching C++ ErrorHandling.hpp OwErrorCode enum
/// Provides detailed error classification for better error handling
/// </summary>
public enum ErrorCode
{
        SUCCESS = 0,
        
        // Profile errors (1-10)
        PROFILE_NOT_FOUND = 1,
        PROFILE_IN_USE = 2,
        PROFILE_CORRUPTED = 3,
        PROFILE_ACCESS_DENIED = 4,
        
        // File system errors (11-20)
        FILE_NOT_FOUND = 11,
        FILE_ACCESS_DENIED = 12,
        FILE_IO_ERROR = 13,
        DIRECTORY_NOT_FOUND = 14,
        DIRECTORY_CREATE_FAILED = 15,
        INSUFFICIENT_DISK_SPACE = 16,
        
        // Archive errors (21-30)
        ARCHIVE_CREATE_FAILED = 21,
        ARCHIVE_EXTRACT_FAILED = 22,
        ARCHIVE_CORRUPTED = 23,
        ARCHIVE_FORMAT_UNSUPPORTED = 24,
        ARCHIVE_PASSWORD_REQUIRED = 25,
        
        // Registry errors (31-40)
        REGISTRY_ACCESS_DENIED = 31,
        REGISTRY_KEY_NOT_FOUND = 32,
        REGISTRY_VALUE_NOT_FOUND = 33,
        REGISTRY_OPERATION_FAILED = 34,
        REGISTRY_HIVE_LOAD_FAILED = 35,
        
        // Permission errors (41-50)
        INSUFFICIENT_PRIVILEGES = 41,
        PRIVILEGE_NOT_HELD = 42,
        ACCESS_DENIED = 43,
        
        // VSS errors (51-60)
        VSS_NOT_AVAILABLE = 51,
        VSS_SNAPSHOT_FAILED = 52,
        VSS_NOT_SUPPORTED = 53,
        
        // Generic errors (90-99)
        GENERIC_FAILURE = 90,
        NOT_IMPLEMENTED = 91,
        INVALID_PARAMETER = 92,
    OUT_OF_MEMORY = 93,
    OPERATION_CANCELLED = 94,
    TIMEOUT = 95
}
