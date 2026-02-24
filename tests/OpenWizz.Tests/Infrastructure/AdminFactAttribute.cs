using System.Security.Principal;

namespace OpenWizz.Tests.Infrastructure;

/// <summary>
/// xUnit <see cref="FactAttribute"/> that auto-skips when the test process
/// does not run with Windows Administrator rights.
/// <para>
/// Many OpenWizz tests require elevated privileges (VSS snapshots,
/// <c>SeBackupPrivilege</c>/<c>SeRestorePrivilege</c>, <c>NetUserAdd</c>,
/// DACL/SACL manipulation). Running them without elevation would produce
/// misleading <c>ACCESS_DENIED</c> failures instead of a clear "skip" signal.
/// </para>
/// </summary>
/// <example>
/// <code>
/// [AdminFact]
/// public void WhenVssSnapshotIsCreatedThenSnapshotIdIsNotEmpty() { ... }
/// </code>
/// </example>
public sealed class AdminFactAttribute : FactAttribute
{
    private static readonly bool s_isAdmin = CheckAdministrator();

    public AdminFactAttribute()
    {
        if (!s_isAdmin)
        {
            Skip = "Requires Administrator privileges — run test host elevated to enable this test.";
        }
    }

    private static bool CheckAdministrator()
    {
        using var identity = WindowsIdentity.GetCurrent();
        var principal = new WindowsPrincipal(identity);
        return principal.IsInRole(WindowsBuiltInRole.Administrator);
    }
}

/// <summary>
/// xUnit <see cref="TheoryAttribute"/> that auto-skips when not running elevated.
/// </summary>
public sealed class AdminTheoryAttribute : TheoryAttribute
{
    private static readonly bool s_isAdmin = CheckAdministrator();

    public AdminTheoryAttribute()
    {
        if (!s_isAdmin)
        {
            Skip = "Requires Administrator privileges — run test host elevated to enable this test.";
        }
    }

    private static bool CheckAdministrator()
    {
        using var identity = WindowsIdentity.GetCurrent();
        var principal = new WindowsPrincipal(identity);
        return principal.IsInRole(WindowsBuiltInRole.Administrator);
    }
}
