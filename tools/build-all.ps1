# OpenWizz global build script (self-contained, single-file)

$ErrorActionPreference = "Stop"
$SolutionRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$outputPath = Join-Path $SolutionRoot "publish"

$projects = @(
    @{ Name = "OpenWizz"; Path = Join-Path $SolutionRoot "ui\OpenWizz.UI.csproj" },
    @{ Name = "OpenWizzCLI"; Path = Join-Path $SolutionRoot "OpenWizzCLI\OpenWizzCLI.csproj" }
)

foreach ($project in $projects) {
    if (!(Test-Path $project.Path)) {
        Write-Warning "Project not found: $($project.Path)"
        continue
    }

    Write-Host "Building $($project.Name)..." -ForegroundColor Cyan
    dotnet publish $project.Path -c Release -r win-x64 -o (Join-Path $outputPath $project.Name) /p:PublishSingleFile=true /p:SelfContained=true /p:PublishTrimmed=true /p:PublishReadyToRun=true
}

Write-Host "Done. Outputs are in /publish" -ForegroundColor Green
