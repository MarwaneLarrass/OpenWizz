// ============================================================================
// EarlyDiagnosticsInterop.cs
// P/Invoke wrapper for C++ early diagnostic functions
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// ============================================================================

using System;
using System.Runtime.InteropServices;
using System.Text;

namespace OpenWizz.UI.Services
{
    /// <summary>
    /// P/Invoke wrapper for native early diagnostics (C++)
    /// These diagnostics run BEFORE .NET fully initializes
    /// </summary>
    public static class EarlyDiagnosticsInterop
    {
        private const string DllName = "OpenWizz.dll";

        // ====================================================================
        // Native Function Imports
        // ====================================================================

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        private static extern IntPtr RunEarlyDiagnostics();

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        private static extern int GetDiagnosticIssueCount(IntPtr reportHandle);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall, CharSet = CharSet.Unicode)]
        private static extern bool GetDiagnosticIssue(
            IntPtr reportHandle,
            int index,
            out int severity,
            StringBuilder category, int categoryLen,
            StringBuilder title, int titleLen,
            StringBuilder description, int descLen,
            StringBuilder suggestedFix, int fixLen,
            out uint errorCode);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        private static extern bool GetDiagnosticStatistics(
            IntPtr reportHandle,
            out int criticalCount,
            out int errorCount,
            out int warningCount,
            out int infoCount,
            out ulong durationMs,
            out bool hasEarlyFailures);

        [DllImport(DllName, CallingConvention = CallingConvention.StdCall)]
        private static extern void FreeDiagnosticReport(IntPtr reportHandle);

        // ====================================================================
        // Managed Wrapper
        // ====================================================================

        /// <summary>
        /// Run native early diagnostics and return a managed report
        /// </summary>
        public static DiagnosticReport? RunEarlyDiagnosticsManaged()
        {
            IntPtr reportHandle = IntPtr.Zero;
            
            try
            {
                // Call native function to run diagnostics
                reportHandle = RunEarlyDiagnostics();
                if (reportHandle == IntPtr.Zero)
                {
                    return CreateErrorReport("Failed to run native early diagnostics", "The native diagnostic engine returned null.");
                }

                // Get statistics
                if (!GetDiagnosticStatistics(
                    reportHandle,
                    out int criticalCount,
                    out int errorCount,
                    out int warningCount,
                    out int infoCount,
                    out ulong durationMs,
                    out bool hasEarlyFailures))
                {
                    return CreateErrorReport("Failed to get diagnostic statistics", "Could not retrieve statistics from native report.");
                }

                // Create managed report
                var report = new DiagnosticReport
                {
                    Duration = TimeSpan.FromMilliseconds(durationMs)
                };

                // Get issue count
                int issueCount = GetDiagnosticIssueCount(reportHandle);

                // Retrieve each issue
                for (int i = 0; i < issueCount; i++)
                {
                    var category = new StringBuilder(256);
                    var title = new StringBuilder(512);
                    var description = new StringBuilder(2048);
                    var suggestedFix = new StringBuilder(1024);

                    if (GetDiagnosticIssue(
                        reportHandle,
                        i,
                        out int severity,
                        category, 256,
                        title, 512,
                        description, 2048,
                        suggestedFix, 1024,
                        out uint errorCode))
                    {
                        var issue = new DiagnosticIssue
                        {
                            Severity = (DiagnosticSeverity)severity,
                            Category = category.ToString(),
                            Title = title.ToString(),
                            Description = description.ToString(),
                            SuggestedFix = suggestedFix.ToString(),
                            DetectedAt = DateTime.Now
                        };

                        // Add Win32 error code if present
                        if (errorCode != 0)
                        {
                            issue.Description += $" (Win32 Error: {errorCode})";
                        }

                        report.Issues.Add(issue);
                    }
                }

                return report;
            }
            catch (DllNotFoundException ex)
            {
                return CreateErrorReport(
                    "OpenWizz.dll not found",
                    $"The native library could not be loaded: {ex.Message}",
                    ex);
            }
            catch (EntryPointNotFoundException ex)
            {
                return CreateWarningReport(
                    "Early diagnostics not available",
                    $"The native library does not include early diagnostic functions: {ex.Message}. The DLL may be outdated.",
                    ex);
            }
            catch (Exception ex)
            {
                return CreateErrorReport(
                    "Early diagnostics failed",
                    $"An unexpected error occurred: {ex.Message}",
                    ex);
            }
            finally
            {
                // Always free the native report
                if (reportHandle != IntPtr.Zero)
                {
                    try
                    {
                        FreeDiagnosticReport(reportHandle);
                    }
                    catch
                    {
                        // Ignore cleanup errors
                    }
                }
            }
        }

        /// <summary>
        /// Create an error report when the native diagnostics themselves fail
        /// </summary>
        private static DiagnosticReport CreateErrorReport(string title, string description, Exception? exception = null)
        {
            var report = new DiagnosticReport();
            report.Issues.Add(new DiagnosticIssue
            {
                Severity = DiagnosticSeverity.Critical,
                Category = "Early Diagnostics",
                Title = title,
                Description = description,
                Exception = exception,
                DetectedAt = DateTime.Now
            });
            return report;
        }

        /// <summary>
        /// Create a warning report for non-critical diagnostics failures
        /// </summary>
        private static DiagnosticReport CreateWarningReport(string title, string description, Exception? exception = null)
        {
            var report = new DiagnosticReport();
            report.Issues.Add(new DiagnosticIssue
            {
                Severity = DiagnosticSeverity.Warning,
                Category = "Early Diagnostics",
                Title = title,
                Description = description,
                Exception = exception,
                DetectedAt = DateTime.Now
            });
            return report;
        }
    }
}
