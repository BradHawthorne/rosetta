$deasmiigs = "build/deasmiigs/Release/deasmiigs.exe"
$asmiigs = "build/asmiigs/Release/asmiigs.exe"

function Get-AllCodeBytes($filePath) {
    $bytes = [System.IO.File]::ReadAllBytes($filePath)
    $pos = 0
    $allCode = New-Object System.Collections.ArrayList
    while ($pos -lt $bytes.Length) {
        if ($pos + 50 -gt $bytes.Length) { break }
        $byteCnt = [BitConverter]::ToInt32($bytes, $pos)
        if ($byteCnt -le 0 -or $pos + $byteCnt -gt $bytes.Length) { break }
        $nameLen = $bytes[$pos + 49]
        $bodyOffset = 49 + 1 + $nameLen
        $bodyStart = $pos + $bodyOffset
        $segEnd = $pos + $byteCnt
        $rpos = $bodyStart
        while ($rpos -lt $segEnd) {
            $opcode = $bytes[$rpos]
            if ($opcode -eq 0x00) { break }
            elseif ($opcode -ge 0x01 -and $opcode -le 0xDF) {
                $rpos++
                for ($i = 0; $i -lt $opcode; $i++) {
                    [void]$allCode.Add($bytes[$rpos + $i])
                }
                $rpos += $opcode
            }
            elseif ($opcode -eq 0xF2) {
                $rpos++
                $len = [BitConverter]::ToInt32($bytes, $rpos)
                $rpos += 4
                for ($i = 0; $i -lt $len; $i++) {
                    [void]$allCode.Add($bytes[$rpos + $i])
                }
                $rpos += $len
            }
            else { break }
        }
        $pos += $byteCnt
    }
    return [byte[]]$allCode.ToArray()
}

# Collect all OMF files for validation
$testFiles = @()

# Original 19 validation files
$origFiles = @(
    "test_aptalk.omf", "test_blaunch.omf", "test_cdremote.omf",
    "test_Dialogs.omf", "test_DISASM.omf", "test_Driver.omf",
    "test_easyaccess.omf", "test_ETalk.omf", "test_Format.omf",
    "test_history.omf", "test_imager.omf", "test_mainline.omf",
    "test_MIDISynth.omf", "test_MSDos.omf", "test_PixelMap2Rgn.omf",
    "test_ram5.omf", "test_RamDisk.omf", "test_SetGCB.omf",
    "test_slinky.omf"
)
foreach ($f in $origFiles) {
    if (Test-Path $f) { $testFiles += @{path=$f; name=([System.IO.Path]::GetFileNameWithoutExtension($f) -replace '^test_','')} }
}

# Additional test files in tests/ directory
$extraFiles = @(
    "tests/game_demo.omf", "tests/sprite_demo.omf", "tests/shooter_demo.omf",
    "tests/test_runtime.omf", "tests/test_mli.omf", "tests/test_debug.omf",
    "tests/test_exitcode_real.omf", "tests/test_end_label.omf",
    "tests/test_macro_forward.omf", "tests/test_macro_while.omf",
    "tests/test_macro_string.omf",
    "tests/test_iigs_io.omf", "tests/test_peephole.omf",
    "tests/test_32bit.omf", "tests/test_ext32_all.omf",
    "tests/test_hardware_demo.omf", "tests/test_util_demo.omf",
    "tests/test_minimal_app.omf", "tests/test_math_string.omf",
    "tests/test_block_move.omf", "tests/test_long_branch.omf",
    "tests/test_multi_seg.omf", "tests/test_jump_table.omf",
    "tests/test_addr_modes.omf",
    "tests/test_native_entry.omf", "tests/test_mode_switch.omf",
    "tests/test_mixed_modes.omf",
    "tests/test_toolbox_calls.omf", "tests/test_stack_indirect.omf",
    "tests/test_long_addr.omf", "tests/test_gsos_inline.omf"
)
foreach ($f in $extraFiles) {
    if (Test-Path $f) { $testFiles += @{path=$f; name=[System.IO.Path]::GetFileNameWithoutExtension($f)} }
}

Write-Host "=== Full Round-Trip Validation ($($testFiles.Count) files) ==="
Write-Host ""

$passed = 0
$failed = 0
$errors = 0

foreach ($entry in $testFiles) {
    $file = $entry.path
    $base = $entry.name
    $srcFile = "rt_tmp_${base}.s"
    $rtFile = "rt_tmp_${base}.omf"

    # Decompile
    $deResult = & $deasmiigs $file -o $srcFile 2>&1
    if ($LASTEXITCODE -ne 0) {
        Write-Host ("{0,-20} DECOMPILE_ERROR" -f $base)
        $errors++
        Remove-Item -Force $srcFile -ErrorAction SilentlyContinue
        continue
    }

    # Assemble
    $asmResult = & $asmiigs $srcFile -o $rtFile 2>&1
    if ($LASTEXITCODE -ne 0) {
        $errMsg = ($asmResult | Select-Object -First 1) -replace "`n",""
        Write-Host ("{0,-20} ASM_FAILED: $errMsg" -f $base)
        $errors++
        Remove-Item -Force $srcFile, $rtFile -ErrorAction SilentlyContinue
        continue
    }

    # Compare all code bytes across all segments
    $origCode = Get-AllCodeBytes $file
    $rtCode = Get-AllCodeBytes $rtFile

    if ($origCode.Length -eq 0 -and $rtCode.Length -eq 0) {
        Write-Host ("{0,-20} EMPTY (no code bytes)" -f $base)
        Remove-Item -Force $srcFile, $rtFile -ErrorAction SilentlyContinue
        continue
    }

    $diffCount = 0
    $maxLen = [Math]::Max($origCode.Length, $rtCode.Length)
    for ($i = 0; $i -lt $maxLen; $i++) {
        $b1 = if ($i -lt $origCode.Length) { $origCode[$i] } else { -1 }
        $b2 = if ($i -lt $rtCode.Length) { $rtCode[$i] } else { -1 }
        if ($b1 -ne $b2) { $diffCount++ }
    }

    if ($diffCount -eq 0 -and $origCode.Length -eq $rtCode.Length) {
        Write-Host ("{0,-20} PASS  ({1}={2} bytes)" -f $base, $origCode.Length, $rtCode.Length)
        $passed++
    } else {
        $sizeDiff = $rtCode.Length - $origCode.Length
        $sign = if ($sizeDiff -ge 0) { "+" } else { "" }
        Write-Host ("{0,-20} DIFF  orig={1} rt={2} ({3}{4}) diffs={5}" -f $base, $origCode.Length, $rtCode.Length, $sign, $sizeDiff, $diffCount)
        $failed++
    }

    # Clean up temp files
    Remove-Item -Force $srcFile, $rtFile -ErrorAction SilentlyContinue
}

Write-Host ""
Write-Host "=== Results: $passed PASS, $failed DIFF, $errors ERROR ==="

if (($passed + $failed + $errors) -eq 0) {
    Write-Host "No validation targets were executed."
    exit 2
}

if ($failed -ne 0 -or $errors -ne 0) {
    exit 1
}

exit 0
