#!/bin/sh
# build_hwproof.sh - build the "Hello from Rosetta" desktop app and an 800K
# bootable ProDOS disk with Rosetta tools only.
#
# usage:
#   build_hwproof.sh ROSETTA_ROOT BUILD_DIR DONOR_IMAGE OUT_DIR [SOURCE_DATE_EPOCH]
#
#   ROSETTA_ROOT  a rosetta checkout (for stdlib/ includes)
#   BUILD_DIR     its CMake build dir containing apps/{asmiigs,linkiigs,diskiigs,dumpiigs}
#   DONOR_IMAGE   YOUR OWN GS/OS 6.0.1 system disk image (.po or .2mg).  Its
#                 system files (PRODOS, SYSTEM/...) are Apple's and are copied
#                 from your image; nothing Apple is shipped with Rosetta.
#   OUT_DIR       where outputs go
#
# Two disks are produced:
#   hwproof.po         GS/OS system files + SYSTEM/START replaced by the app
#                      (boots straight into "Hello from Rosetta"); no Finder,
#                      BASIC.SYSTEM or SYSTEM/P8, so it fits on 800K.
#   hwproof_finder.po  full donor system + the app as /HWPROOF (launch from the
#                      Finder); only fits if the donor plus the app is <= 800K.
set -eu

ROOT=$1; BUILD=$2; DONOR=$3; OUT=$4
export SOURCE_DATE_EPOCH="${5:-1765900800}"   # fixed timestamp: reproducible images
HERE=$(cd "$(dirname "$0")" && pwd)
ASM=$BUILD/apps/asmiigs/asmiigs
LINK=$BUILD/apps/linkiigs/linkiigs
DISK=$BUILD/apps/diskiigs/diskiigs

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
cd "$OUT"

echo "== assemble"
# HWPROOF_SRC builds another single-file app the same way (ROS-3: the macro
# proof, stdlib/examples/minimal_app.s); the output is still named HWPROOF.
"$ASM" "${HWPROOF_SRC:-$HERE/hwproof.s}" -o hwproof.omf -I "$ROOT"
echo "== link (S16, auxtype \$DB03 like GS/OS START)"
"$LINK" hwproof.omf -o HWPROOF -t S16 -at '$DB03' -m hwproof.map
echo "== check it is a load file the System Loader accepts"
"$LINK" --verify HWPROOF
python3 "$ROOT/scripts/omf_load_records.py" HWPROOF

echo "== extract your GS/OS system files (both forks + metadata)"
rm -rf donor && mkdir donor
"$DISK" extract-all "$DONOR" donor --meta

echo "== disk 1: boot straight into the app (SYSTEM/START), Finder kept for Quit"
python3 "$HERE/mkdisk.py" donor HWPROOF manifest.json
rm -f hwproof.po
if ! "$DISK" build --manifest manifest.json -o hwproof.po; then
    echo "note: the donor's Finder does not fit beside the app; disk 1 leaves it out"
    python3 "$HERE/mkdisk.py" donor HWPROOF manifest.json no-finder
    rm -f hwproof.po
    "$DISK" build --manifest manifest.json -o hwproof.po
fi
"$DISK" verify --manifest manifest.json hwproof.po

echo "== disk 2: Finder disk with the app as /HWPROOF (optional)"
python3 "$HERE/mkdisk.py" donor HWPROOF manifest_finder.json keep-finder
rm -f hwproof_finder.po
if "$DISK" build --manifest manifest_finder.json -o hwproof_finder.po; then
    "$DISK" verify --manifest manifest_finder.json hwproof_finder.po
else
    echo "note: donor system + app does not fit on 800K; hwproof_finder.po not built"
    rm -f hwproof_finder.po
fi

echo "== 2MG copies (for tools that want a 2IMG header)"
for f in hwproof hwproof_finder; do
    [ -f $f.po ] && "$DISK" convert $f.po $f.2mg
done

echo "== listings"
"$DISK" info hwproof.po
"$DISK" list hwproof.po -l -R
echo "== sha256"
sha256sum HWPROOF hwproof.po hwproof.2mg hwproof_finder.po hwproof_finder.2mg "$ASM" "$LINK" "$DISK" 2>/dev/null || true

