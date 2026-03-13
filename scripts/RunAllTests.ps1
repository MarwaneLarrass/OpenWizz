param([ValidateSet("Debug","Release")][string]$Configuration="Debug",[switch]$SkipCpp,[switch]$SkipCSharp,[string]$Filter="",[switch]$ShowVerbose,[switch]$All,[Parameter(ValueFromRemainingArguments=$true)][string[]]$ExtraArgs)
$ErrorActionPreference="Stop"
$global:AllTestsPassed=$true
if ($ExtraArgs -contains "--all") { $All = $true }
if ($All) { $SkipCpp = $false; $SkipCSharp = $false }
$RepoRoot=Split-Path $PSScriptRoot -Parent
$CppTestRunner=Join-Path $RepoRoot "x64\$Configuration\TestRunner.exe"
$CSharpTestProject=Join-Path $RepoRoot "tests\dotnet\OpenWizz.Tests\OpenWizz.Tests.csproj"
function Write-SectionHeader { param([string]$Title); Write-Host ""; Write-Host "===============================================================" -ForegroundColor Cyan; Write-Host "  $Title" -ForegroundColor Cyan; Write-Host "===============================================================" -ForegroundColor Cyan; Write-Host "" }
function Write-OK { param([string]$Message); Write-Host "[PASS] $Message" -ForegroundColor Green }
function Write-Fail { param([string]$Message); Write-Host "[FAIL] $Message" -ForegroundColor Red; $global:AllTestsPassed=$false }
function Write-Warn { param([string]$Message); Write-Host "[WARN] $Message" -ForegroundColor Yellow }
function Test-AdminRights { $id=[Security.Principal.WindowsIdentity]::GetCurrent(); $p=New-Object Security.Principal.WindowsPrincipal($id); return $p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator) }
Write-SectionHeader "OpenWizz Unified Test Suite"
Write-Host "Configuration: $Configuration" -ForegroundColor Gray
Write-Host "Repository:    $RepoRoot" -ForegroundColor Gray
Write-Host ""
$isAdmin=Test-AdminRights
if (-not $isAdmin) { Write-Warn "Not running as Administrator - some tests may be skipped"; Write-Host "   Admin tests require: VSS snapshots, NetUserAdd, SeBackupPrivilege" -ForegroundColor Gray }
if (-not $SkipCpp) {
    Write-SectionHeader "C++ Native Tests (TestRunner.exe)"
    if (-not (Test-Path $CppTestRunner)) {
        Write-Fail "TestRunner.exe not found at: $CppTestRunner"
        Write-Host "   Build the TestRunner project first (x64 $Configuration)" -ForegroundColor Gray
    } elseif (-not $isAdmin -and -not $All) {
        Write-Warn "C++ TestRunner.exe requires elevation - skipped (use -All or --all to force with UAC prompt)"
    } else { try {
        Write-Host "Executing: $CppTestRunner" -ForegroundColor Gray; Write-Host ""
        if (-not $isAdmin) {
            Write-Warn "Requesting UAC elevation for TestRunner.exe..."
            $cppProcess=Start-Process -FilePath $CppTestRunner -Verb RunAs -Wait -PassThru
        } else {
            $cppProcess=Start-Process -FilePath $CppTestRunner -NoNewWindow -Wait -PassThru
        }
        Write-Host ""
        if ($cppProcess.ExitCode -eq 0) { Write-OK "C++ tests passed" } else { Write-Fail "C++ tests failed (exit code: $($cppProcess.ExitCode))" }
    } catch { Write-Fail "Failed to run C++ tests: $_" } }
} else { Write-Host "[SKIP] C++ tests skipped (-SkipCpp)" -ForegroundColor DarkGray }
if (-not $SkipCSharp) {
    Write-SectionHeader "C# Managed Tests (xUnit)"
    if (-not (Test-Path $CSharpTestProject)) {
        Write-Fail "C# test project not found at: $CSharpTestProject"
    } else { try {
        Write-Host "Executing: dotnet test $CSharpTestProject" -ForegroundColor Gray; Write-Host ""
        $verbosity="minimal"; if ($ShowVerbose) { $verbosity="normal" }
        $dotnetArgs=@("test",$CSharpTestProject,"--configuration",$Configuration,"--verbosity",$verbosity,"--no-build")
        if ($Filter) { $dotnetArgs+="--filter",$Filter }
        $dotnetProcess=Start-Process -FilePath "dotnet" -ArgumentList $dotnetArgs -NoNewWindow -Wait -PassThru
        Write-Host ""
        if ($dotnetProcess.ExitCode -eq 0) { Write-OK "C# tests passed" } else { Write-Fail "C# tests failed (exit code: $($dotnetProcess.ExitCode))" }
    } catch { Write-Fail "Failed to run C# tests: $_" } }
} else { Write-Host "[SKIP] C# tests skipped (-SkipCSharp)" -ForegroundColor DarkGray }
Write-SectionHeader "Test Summary"
if ($global:AllTestsPassed) { Write-OK "All test suites passed"; exit 0 } else {
    Write-Fail "One or more test suites failed"
    Write-Host ""
    Write-Host "Troubleshooting:" -ForegroundColor Yellow
    Write-Host "  - Ensure both projects are built in $Configuration configuration" -ForegroundColor Gray
    Write-Host "  - Run with elevated privileges for admin tests" -ForegroundColor Gray
    Write-Host "  - Check test output above for specific failures" -ForegroundColor Gray
    exit 1
}
