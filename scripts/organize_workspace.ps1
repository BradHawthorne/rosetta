param(
    [switch]$Apply
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$artifactRoot = Join-Path $repoRoot "validation/artifacts/root-output"

$rootGlobs = @(
    "test_*.omf",
    "test_*.lst",
    "testiigs_wrapper.omf",
    "testiigs_wrapper.s",
    "rt_tmp.*",
    "tmp_*.s",
    "tmp_*.json"
)

$rootFiles = @()
foreach ($glob in $rootGlobs) {
    $rootFiles += Get-ChildItem -Path (Join-Path $repoRoot $glob) -File -ErrorAction SilentlyContinue
}
$rootFiles = $rootFiles | Sort-Object FullName -Unique

$pycacheDirs = Get-ChildItem -Path $repoRoot -Directory -Recurse -Filter "__pycache__" -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -notmatch "\\.git(\\|$)" }

Write-Host "Workspace organization report"
Write-Host "  root artifacts found: $($rootFiles.Count)"
Write-Host "  __pycache__ dirs found: $($pycacheDirs.Count)"
Write-Host "  mode: $(if ($Apply) { 'APPLY' } else { 'DRY-RUN' })"

if (-not $Apply) {
    if ($rootFiles.Count -gt 0) {
        Write-Host ""
        Write-Host "Root artifacts that would be moved:"
        $rootFiles | ForEach-Object { Write-Host "  - $($_.FullName)" }
    }
    if ($pycacheDirs.Count -gt 0) {
        Write-Host ""
        Write-Host "__pycache__ directories that would be removed:"
        $pycacheDirs | ForEach-Object { Write-Host "  - $($_.FullName)" }
    }
    exit 0
}

if ($rootFiles.Count -gt 0) {
    New-Item -Path $artifactRoot -ItemType Directory -Force | Out-Null
    foreach ($file in $rootFiles) {
        $dest = Join-Path $artifactRoot $file.Name
        Move-Item -Path $file.FullName -Destination $dest -Force
    }
}

foreach ($dir in $pycacheDirs) {
    Remove-Item -Path $dir.FullName -Recurse -Force
}

Write-Host ""
Write-Host "Organization complete."
Write-Host "  moved root artifacts: $($rootFiles.Count)"
Write-Host "  removed __pycache__ dirs: $($pycacheDirs.Count)"
