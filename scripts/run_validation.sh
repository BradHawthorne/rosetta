#!/bin/bash
# Rosetta Validation Suite - Tests against Apple IIgs System 6.0.1 source
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROSETTA_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

WORKDIR="${ROSETTA_VALIDATION_TMP:-/tmp/rosetta_validation}"
mkdir -p "$WORKDIR"
cd "$WORKDIR"

ASM="${TESTIIGS_ASMIIGS:-}"
if [ -z "$ASM" ]; then
    for candidate in \
        "$ROSETTA_ROOT/build/apps/asmiigs/asmiigs" \
        "$ROSETTA_ROOT/build/apps/asmiigs/Release/asmiigs.exe" \
        "$ROSETTA_ROOT/build/Release/asmiigs.exe" \
        "$ROSETTA_ROOT/build-mingw/apps/asmiigs/asmiigs.exe"
    do
        if [ -x "$candidate" ] || [ -f "$candidate" ]; then
            ASM="$candidate"
            break
        fi
    done
fi

if [ -z "$ASM" ]; then
    echo "Error: asmiigs not found. Set TESTIIGS_ASMIIGS to the executable path."
    exit 1
fi

MPW_DIR="${ROSETTA_MPW_DIR:-$ROSETTA_ROOT/validation/source}"
if [ ! -d "$MPW_DIR" ]; then
    echo "Error: MPW source not found. Set ROSETTA_MPW_DIR to your MPW source path."
    exit 1
fi

# All include directories - comprehensive list
INCLUDES=(
    "$MPW_DIR/GS.OS"
    "$MPW_DIR/GS.OS/Common"
    "$MPW_DIR/GS.OS/Boot"
    "$MPW_DIR/GS.OS/NetBoot"
    "$MPW_DIR/GS.OS/NetBoot/Console"
    "$MPW_DIR/GS.OS/NetBoot/Logon"
    "$MPW_DIR/GS.OS/NetBoot/Start"
    "$MPW_DIR/GS.OS/NetBoot/Selector"
    "$MPW_DIR/GS.OS/Loader"
    "$MPW_DIR/GS.OS/Loader/ExpressLoad"
    "$MPW_DIR/GS.OS/Drivers"
    "$MPW_DIR/GS.OS/Drivers/ATalk"
    "$MPW_DIR/GS.OS/Drivers/ATRam"
    "$MPW_DIR/GS.OS/Drivers/ATRom"
    "$MPW_DIR/GS.OS/FSTs"
    "$MPW_DIR/GS.OS/FSTs/AppleShare"
    "$MPW_DIR/GS.OS/FSTs/AppleShare/Src"
    "$MPW_DIR/GS.OS/P8"
    "$MPW_DIR/GS.OS/OS"
    "$MPW_DIR/GS.OS/OS/SCM"
    "$MPW_DIR/A.U.G/Finder"
    "$MPW_DIR/A.U.G/CtlPanel"
    "$MPW_DIR/A.U.G/CDRemote"
    "$MPW_DIR/A.U.G/Installer"
    "$MPW_DIR/BASIC.SYSTEM"
    "$MPW_DIR/Debugger"
    "$MPW_DIR/GSToolbox"
    "$MPW_DIR/GSToolbox/Animation"
    "$MPW_DIR/GSToolbox/ControlMgr"
    "$MPW_DIR/GSToolbox/DialogMgr"
    "$MPW_DIR/GSToolbox/LineEdit"
    "$MPW_DIR/GSToolbox/MM"
    "$MPW_DIR/GSToolbox/Midi/MidiTools"
    "$MPW_DIR/GSToolbox/Patch/Patch2"
    "$MPW_DIR/GSToolbox/PrintMgr"
    "$MPW_DIR/GSToolbox/QD"
    "$MPW_DIR/GSToolbox/QDAux"
    "$MPW_DIR/GSToolbox/SANE"
    "$MPW_DIR/GSToolbox/TextEdit"
    "$MPW_DIR/GSToolbox/WindMgr"
    "$MPW_DIR/GSFirmware"
    "$ROSETTA_ROOT/includes/orca"
    "$ROSETTA_ROOT/includes/apw"
)

passed=0
failed=0
skipped=0
total_found=0

is_root_source() {
    grep -qi "INCLUDE.*\.macros\|INCLUDE.*M16\." "$1" 2>/dev/null
}

echo "=========================================="
echo "Rosetta Full Validation Suite"
echo "=========================================="
echo "(Only testing root files - fragments tested via INCLUDE)"
echo ""

while IFS= read -r -d '' file; do
    total_found=$((total_found + 1))

    if ! is_root_source "$file"; then
        skipped=$((skipped + 1))
        continue
    fi

    dir=$(dirname "$file")

    # AUDIT T-6 (2026-04): Build include arguments as an array to preserve
    # quoting when any path contains spaces (e.g. Windows Documents dirs).
    # Previous version concatenated into a single string and broke on spaces.
    INC_ARGS=("-I$dir")
    for inc in "${INCLUDES[@]}"; do
        INC_ARGS+=("-I$inc")
    done

    # Run assembler with timeout (skip files that hang)
    if timeout 30 "$ASM" "${INC_ARGS[@]}" "$file" -o /tmp/test.omf > /tmp/asm.log 2>&1; then
        passed=$((passed + 1))
    else
        failed=$((failed + 1))
    fi
done < <(find "$MPW_DIR" -type f \( -name "*.asm" -o -name "*.src" -o -name "*.a" -o -name "*.aii" -o -name "*.s" \) -print0 2>/dev/null)

total=$((passed + failed))
echo ""
echo "Results: $passed passed, $failed failed out of $total root files"
echo "         ($skipped fragment files skipped, $total_found total found)"
if [ $total -gt 0 ]; then
    pct=$((passed * 100 / total))
    echo "Success rate: $pct%"
fi

if [ "$total" -eq 0 ]; then
    echo "No validation targets were executed."
    exit 2
fi

if [ "$failed" -ne 0 ]; then
    exit 1
fi
