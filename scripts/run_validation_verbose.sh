#!/bin/bash
# Rosetta Validation Suite - Verbose (shows failures)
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
    "$MPW_DIR/GS.OS/Drivers"
    "$MPW_DIR/GS.OS/Drivers/ATalk"
    "$MPW_DIR/GS.OS/Drivers/ATRam"
    "$MPW_DIR/GS.OS/Drivers/ATRom"
    "$MPW_DIR/GS.OS/FSTs"
    "$MPW_DIR/GS.OS/FSTs/AppleShare"
    "$MPW_DIR/GS.OS/FSTs/AppleShare/Src"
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
    "$MPW_DIR/GSToolbox/FontMgr"
    "$MPW_DIR/GSToolbox/LineEdit"
    "$MPW_DIR/GSToolbox/ListMgr"
    "$MPW_DIR/GSToolbox/MenuMgr"
    "$MPW_DIR/GSToolbox/PrintMgr"
    "$MPW_DIR/GSToolbox/Scrap"
    "$MPW_DIR/GSToolbox/TextEdit"
    "$MPW_DIR/GSToolbox/WindMgr"
    "$ROSETTA_ROOT/includes/orca"
    "$ROSETTA_ROOT/includes/apw"
)

passed=0
failed=0
skipped=0

is_root_source() {
    grep -qi "INCLUDE.*\.macros\|INCLUDE.*M16\." "$1" 2>/dev/null
}

echo "=========================================="
echo "Rosetta Validation - Failures Only"
echo "=========================================="

while IFS= read -r -d '' file; do
    if ! is_root_source "$file"; then
        skipped=$((skipped + 1))
        continue
    fi

    dir=$(dirname "$file")
    # AUDIT T-6 (2026-04): array, not string, to preserve quoting on paths with spaces
    INC_ARGS=("-I$dir")
    for inc in "${INCLUDES[@]}"; do
        INC_ARGS+=("-I$inc")
    done

    if timeout 180 "$ASM" "${INC_ARGS[@]}" "$file" -o /tmp/test.omf > /tmp/asm.log 2>&1; then
        passed=$((passed + 1))
    else
        failed=$((failed + 1))
        echo ""
        echo "FAILED: $file"
        head -10 /tmp/asm.log
    fi
done < <(find "$MPW_DIR" -type f \( -name "*.asm" -o -name "*.src" -o -name "*.a" -o -name "*.aii" -o -name "*.s" \) -print0 2>/dev/null)

total=$((passed + failed))
echo ""
echo "=========================================="
echo "Results: $passed passed, $failed failed out of $total"
echo "Skipped: $skipped fragments"

if [ "$total" -eq 0 ]; then
    echo "No validation targets were executed."
    exit 2
fi

if [ "$failed" -ne 0 ]; then
    exit 1
fi
