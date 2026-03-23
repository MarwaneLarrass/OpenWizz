// ============================================================================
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

namespace OpenWizz.Core;

/// <summary>
/// Orchestrates ForensiT Transwiz.exe operations for profile backup and restore.
/// </summary>
/// <remarks>
/// <para>
/// Before each execution the orchestrator generates a <c>Transwiz.config</c> XML
/// file next to the executable. The process is run asynchronously and its exit code
/// and log output are intercepted for telemetry.
/// </para>
/// <para>
/// <b>Export</b> creates a Zip64 <c>.trans.zip</c> archive. A WMI session check and
/// read-only <c>chkdsk</c> are run before launch to prevent silent failures.
/// </para>
/// <para>
/// <b>Import</b> restores the archive and then applies critical post-restore
/// healing routines (UsrClass.dat cleanup, OneDrive redirection check).
/// </para>
/// </remarks>
public interface IExternalEngineOrchestrator
{
    /// <summary>
    /// Export (backup) a user profile using Transwiz.exe.
    /// </summary>
    /// <param name="options">Export parameters including source account and destination path.</param>
    /// <param name="progress">Optional progress reporter.</param>
    /// <param name="cancellationToken">Token to cancel the operation.</param>
    Task<ExternalEngineOperationResult> ExportAsync(
        ExternalEngineExportOptions options,
        IProgress<OperationProgress>? progress = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Import (restore) a user profile using Transwiz.exe,
    /// followed by post-restore healing routines.
    /// </summary>
    /// <param name="options">Restore parameters including the archive path.</param>
    /// <param name="progress">Optional progress reporter.</param>
    /// <param name="cancellationToken">Token to cancel the operation.</param>
    Task<ExternalEngineOperationResult> ImportAsync(
        ExternalEngineRestoreOptions options,
        IProgress<OperationProgress>? progress = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Validate that the Transwiz.exe executable exists and is accessible.
    /// </summary>
    /// <param name="config">Configuration containing the executable path.</param>
    bool ValidateInstallation(ExternalEngineConfig config);
}
