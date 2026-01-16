// ============================================================================
// ProfileStatus.cs
// Profile status enumeration
//
// Copyright (C) 2024-2026 OpenWizz Contributors
// This file is part of OpenWizz.
// ============================================================================

namespace OpenWizz.UI.Models
{
    /// <summary>
    /// Profile status enumeration
    /// </summary>
    public enum ProfileStatus
    {
        Active,
        Inactive,
        Domain,
        DomainCached,
        NeverOpened,
        Orphaned,
        Special,
        Disabled
    }
}
