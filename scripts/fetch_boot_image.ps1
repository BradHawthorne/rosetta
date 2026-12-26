param(
    [Parameter(Mandatory = $true, Position = 0)]
    [string]$Source,
    [string]$OutPath
)

$repoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
if (-not $OutPath) {
    $OutPath = Join-Path $repoRoot "templates\boot\boot.2mg"
}

$targetDir = Split-Path -Parent $OutPath
if (-not $targetDir) {
    Write-Error "Invalid output path."
    exit 1
}

New-Item -ItemType Directory -Force -Path $targetDir | Out-Null

if ($Source -match '^https?://') {
    Invoke-WebRequest -Uri $Source -OutFile $OutPath
} else {
    if (-not (Test-Path -LiteralPath $Source)) {
        Write-Error "Source file not found: $Source"
        exit 1
    }
    Copy-Item -LiteralPath $Source -Destination $OutPath -Force
}

if (-not (Test-Path -LiteralPath $OutPath)) {
    Write-Error "Boot image was not created."
    exit 1
}

if ((Get-Item -LiteralPath $OutPath).Length -le 0) {
    Write-Error "Boot image is empty."
    exit 1
}

Write-Host "Boot image saved to $OutPath"
