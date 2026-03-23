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

using OpenWizz.Core;

namespace OpenWizz.UI.Helpers;

/// <summary>
/// Maps Transwiz.exe process exit codes (Win32 error codes) to
/// structured <see cref="ExternalEngineExitInfo"/> results for telemetry.
/// </summary>
internal static class ExternalEngineExitCodeMapper
{
    // Well-known Win32 error codes returned by Transwiz
    private const int ErrorSuccess = 0;
    private const int ErrorFileNotFound = 2;
    private const int ErrorPathNotFound = 3;
    private const int ErrorAccessDenied = 5;
    private const int ErrorInvalidParameter = 87;

    /// <summary>
    /// Map a process exit code to a structured result.
    /// </summary>
    /// <param name="exitCode">The raw exit code from <see cref="System.Diagnostics.Process.ExitCode"/>.</param>
    public static ExternalEngineExitInfo Map(int exitCode)
    {
        return exitCode switch
        {
            ErrorSuccess => new ExternalEngineExitInfo
            {
                ExitCode = exitCode,
                CategoryName = "ERROR_SUCCESS",
                Description = "Operation completed successfully.",
                IsSuccess = true
            },
            ErrorFileNotFound => new ExternalEngineExitInfo
            {
                ExitCode = exitCode,
                CategoryName = "ERROR_FILE_NOT_FOUND",
                Description = "Source account not found in the registry ProfileList, or archive file missing.",
                IsSuccess = false
            },
            ErrorPathNotFound => new ExternalEngineExitInfo
            {
                ExitCode = exitCode,
                CategoryName = "ERROR_PATH_NOT_FOUND",
                Description = "Network path inaccessible or destination directory does not exist.",
                IsSuccess = false
            },
            ErrorAccessDenied => new ExternalEngineExitInfo
            {
                ExitCode = exitCode,
                CategoryName = "ERROR_ACCESS_DENIED",
                Description = "Access denied. The application must run with administrator privileges (UAC elevation required).",
                IsSuccess = false
            },
            ErrorInvalidParameter => new ExternalEngineExitInfo
            {
                ExitCode = exitCode,
                CategoryName = "ERROR_INVALID_PARAMETER",
                Description = "Invalid command-line syntax or malformed Transwiz.config XML.",
                IsSuccess = false
            },
            _ => new ExternalEngineExitInfo
            {
                ExitCode = exitCode,
                CategoryName = $"ERROR_UNKNOWN_{exitCode}",
                Description = $"Unexpected exit code {exitCode}. Check the Transwiz log file for details.",
                IsSuccess = false
            }
        };
    }
}
