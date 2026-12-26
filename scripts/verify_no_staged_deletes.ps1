param(
    [switch]$AllowDeletes
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$staged = git -c core.quotepath=false diff --cached --name-status
$deletes = @()

foreach ($line in $staged) {
    if ($line.StartsWith("D`t") -or $line.StartsWith("R") -or $line.StartsWith("C")) {
        # R/C are allowed moves/copies; only hard delete should fail.
        if ($line.StartsWith("D`t")) {
            $deletes += $line
        }
    }
}

if ($deletes.Count -eq 0) {
    Write-Host "OK: no staged deletions detected."
    exit 0
}

if ($AllowDeletes) {
    Write-Host "WARNING: staged deletions allowed by -AllowDeletes."
    $deletes | ForEach-Object { Write-Host "  $_" }
    exit 0
}

Write-Host "ERROR: staged deletions detected. Commit blocked."
$deletes | ForEach-Object { Write-Host "  $_" }
Write-Host ""
Write-Host "If this is intentional and merge coverage is verified, rerun with -AllowDeletes."
exit 2
