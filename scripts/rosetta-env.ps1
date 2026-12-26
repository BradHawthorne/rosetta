<# Windows host-toolchain preflight shared by Rosetta build and validation scripts. #>

function Initialize-RosettaBuildEnvironment {
    [CmdletBinding()]
    param([switch]$Quiet)

    if (-not $IsWindows) { return $null }

    $candidates = @()
    if ($env:ROSETTA_UCRT_BIN) { $candidates += $env:ROSETTA_UCRT_BIN }
    if ($env:MSYS2_ROOT) { $candidates += (Join-Path $env:MSYS2_ROOT 'ucrt64\bin') }
    $candidates += 'C:\msys64\ucrt64\bin'

    $runtime = $candidates | Where-Object {
        $_ -and
        (Test-Path (Join-Path $_ 'libstdc++-6.dll')) -and
        (Test-Path (Join-Path $_ 'libwinpthread-1.dll'))
    } | Select-Object -First 1

    if (-not $runtime) {
        throw ('Rosetta MinGW UCRT runtime not found. Set ROSETTA_UCRT_BIN to ' +
               'the ucrt64\bin directory containing libstdc++-6.dll and ' +
               'libwinpthread-1.dll. Without it GCC subprocesses can exit 1 ' +
               'without a diagnostic even though cc --version succeeds.')
    }

    $parts = $env:PATH -split ';'
    if ($parts -notcontains $runtime) { $env:PATH = "$runtime;$env:PATH" }

    $cc = Join-Path $runtime 'cc.exe'
    $cc1 = Get-ChildItem (Join-Path $runtime '..\lib\gcc\x86_64-w64-mingw32') `
                         -Filter cc1.exe -Recurse -File -ErrorAction SilentlyContinue |
           Select-Object -First 1
    if (-not (Test-Path $cc) -or -not $cc1) {
        throw "Incomplete Rosetta MinGW toolchain under $runtime (cc.exe/cc1.exe missing)."
    }

    & $cc1.FullName --version *> $null
    if ($LASTEXITCODE -ne 0) {
        throw "GCC cc1 preflight failed with exit $LASTEXITCODE under $runtime."
    }

    if (-not $Quiet) {
        Write-Host "Rosetta host runtime: $runtime" -ForegroundColor DarkCyan
    }
    return $runtime
}
