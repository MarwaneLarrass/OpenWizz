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
using System.Threading;
using System.Threading.Tasks;

namespace OpenWizz.Core;

/// <summary>
/// Interface for importing profiles from the Transwiz (.transwiz) archive format.
/// </summary>
/// <remarks>
/// <para>
/// Transwiz archives use Microsoft Cabinet (CAB) format or ZIP.
/// The module extracts to a staging folder, parses configuration metadata,
/// and feeds the extracted data into the standard OpenWizz import pipeline.
/// </para>
/// </remarks>
public interface ITranswizImportService
{
    /// <summary>
    /// Validate a Transwiz archive and return its metadata without extracting.
    /// </summary>
    Task<TranswizArchiveInfo> ValidateArchiveAsync(
        string archivePath,
        string? password = null,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Import a Transwiz archive by extracting to staging, mapping data,
    /// and feeding into the standard migration pipeline.
    /// </summary>
    Task<TranswizImportResult> ImportAsync(
        TranswizImportOptions options,
        IProgress<OperationProgress>? progress = null,
        CancellationToken cancellationToken = default);
}
