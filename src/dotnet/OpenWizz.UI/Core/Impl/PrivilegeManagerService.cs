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

using System;
using System.Collections.Generic;
using System.Threading.Tasks;
using OpenWizz.UI.Interop;

namespace OpenWizz.Core.Impl;

/// <summary>
/// IPrivilegeManager implementation that delegates to the existing P/Invoke layer.
/// This provides a testable, injectable interface over the static PrivilegeManager.
/// </summary>
public sealed class PrivilegeManagerService : IPrivilegeManager
{
    #region Properties

    public bool IsAdministrator => PrivilegeManager.IsRunAsAdmin;

    public bool AreCorePrivilegesEnabled => PrivilegeManager.IsReadyForMigration;

    public bool IsReadyForMigration => PrivilegeManager.IsReadyForMigration;

    #endregion

    #region Core Operations

    public PrivilegeEnablementResult EnableCorePrivileges()
    {
        var nativeResult = PrivilegeManager.EnableCorePrivilegesEx();
        return ConvertResult(nativeResult);
    }

    public bool EnablePrivilege(string privilegeName)
    {
        return PrivilegeManager.EnablePrivilege(privilegeName);
    }

    public bool DisablePrivilege(string privilegeName)
    {
        // Note: The native layer doesn't currently support disabling
        // Privileges are typically disabled when the process exits
        return false;
    }

    public IReadOnlyList<PrivilegeInfo> GetCorePrivilegeStates()
    {
        var nativeStates = PrivilegeManager.GetCorePrivilegesState();
        var result = new List<PrivilegeInfo>(nativeStates.Length);
        
        foreach (var state in nativeStates)
        {
            result.Add(new PrivilegeInfo
            {
                Name = state.Name,
                IsPresent = state.IsPresent,
                IsEnabled = state.IsEnabled
            });
        }
        
        return result;
    }

    public string GetDiagnostics()
    {
        return PrivilegeManager.GetDiagnostics();
    }

    public Task<PrivilegeEnablementResult> EnsureMigrationPrivilegesAsync()
    {
        return Task.Run(() =>
        {
            var nativeResult = PrivilegeManager.EnsureMigrationPrivileges();
            return ConvertResult(nativeResult);
        });
    }

    #endregion

    #region Conversion

    /// <summary>
    /// Convert from existing PrivilegeResult to interface's PrivilegeEnablementResult
    /// </summary>
    private static PrivilegeEnablementResult ConvertResult(PrivilegeResult native)
    {
        return new PrivilegeEnablementResult
        {
            Success = native.Success,
            IsAdministrator = native.IsAdmin,
            BackupPrivilegeEnabled = native.BackupPrivilegeEnabled,
            RestorePrivilegeEnabled = native.RestorePrivilegeEnabled,
            ErrorMessage = native.ErrorMessage,
            Win32ErrorCode = native.Win32Error
        };
    }

    #endregion
}
