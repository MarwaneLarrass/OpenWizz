// ============================================================================
// GlobalSuppressions.cs
// Global analyzer suppressions for the OpenWizz.UI project
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
//
// OpenWizz is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// OpenWizz is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with OpenWizz.  If not, see <https://www.gnu.org/licenses/>.
// ============================================================================

using System.Diagnostics.CodeAnalysis;

// CA1303: Do not pass literals as localized parameters
// Justification: This is a localization framework - placeholder strings for missing keys
// should NOT themselves be localized as that would create circular dependencies
[assembly: SuppressMessage("Microsoft.Globalization", "CA1303:Do not pass literals as localized parameters",
    Justification = "Localization framework placeholders should not be localized",
    Scope = "namespaceanddescendants", Target = "~N:OpenWizz.UI.Resources")]

// CA1031: Do not catch general exception types
// Justification: Top-level error handlers need to catch all exceptions to prevent crashes
[assembly: SuppressMessage("Microsoft.Design", "CA1031:Do not catch general exception types",
    Justification = "Top-level handlers must catch all exceptions",
    Scope = "member", Target = "~M:OpenWizz.UI.App.OnStartup(System.Windows.StartupEventArgs)")]

// IDE0058: Expression value is never used
// Justification: Some async operations are intentionally fire-and-forget
[assembly: SuppressMessage("Style", "IDE0058:Expression value is never used",
    Justification = "Fire-and-forget async operations by design")]

// CA1716: Identifiers should not match keywords
// Justification: "Module" and "Key" are common property names in localization contexts
// and don't conflict with C# keywords
[assembly: SuppressMessage("Microsoft.Naming", "CA1716:Identifiers should not match keywords",
    Justification = "Property names are contextually appropriate",
    Scope = "type", Target = "~T:OpenWizz.UI.Resources.LocalizedExtension")]

// CA1822: Mark members as static
// Justification: WPF event handlers and XAML-bound methods cannot be static
[assembly: SuppressMessage("Microsoft.Performance", "CA1822:Mark members as static",
    Justification = "WPF event handlers cannot be static",
    Scope = "namespaceanddescendants", Target = "~N:OpenWizz.UI.Views")]

// CA2007: Do not directly await a Task without ConfigureAwait
// Justification: In WPF applications, we need to return to the UI context by default
[assembly: SuppressMessage("Microsoft.Reliability", "CA2007:Consider calling ConfigureAwait on the awaited task",
    Justification = "WPF requires UI thread context continuation by default")]

// S1135: Complete the task associated to this 'TODO' comment
// Justification: TODOs are intentional markers for future work
[assembly: SuppressMessage("Major Code Smell", "S1135:Track uses of \"TODO\" tags",
    Justification = "TODOs are intentional development markers")]

// S3903: Types should be defined in named namespaces
// Justification: Global using statements in C# 10+ are in the global namespace
[assembly: SuppressMessage("Minor Code Smell", "S3903:Types should be defined in named namespaces",
    Justification = "Global usings are at global scope by design")]
