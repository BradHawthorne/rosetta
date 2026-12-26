#!/bin/sh
# build_templates_proof.sh - build the four templates (sys16, nda, cda, tool)
# with Rosetta and the 800K boot disks that exercise them in an emulator or on
# a real IIgs (ROS-3).
#
#   build_templates_proof.sh ROSETTA_ROOT BUILD_DIR DONOR OUT_DIR
#
#   DONOR  YOUR OWN GS/OS 6.0.1 system disk image (.po/.2mg), or a directory
#          already made from one with  diskiigs extract-all IMAGE DIR --meta.
#
# Disk sys16.po:  templates/sys16 as SYSTEM/START (the Finder kept): it starts
#                 and stops the core tools and quits with QuitGS, so a good
#                 boot ends in the Finder.
# Disk host.po:   validation/templates/tmplhost.s as SYSTEM/START, plus
#                 templates/nda as SYSTEM/DESK.ACCS/ROSNDA ($B8),
#                 templates/cda as SYSTEM/DESK.ACCS/ROSCDA ($B9) and
#                 templates/tool as SYSTEM/TOOLS/TOOL060 ($BA).  The donor's
#                 CONTROLPANEL NDA is left off, so ROSNDA is NDA item 1.  The
#                 host shows "Tool 60 (templates/tool): OK" when LoadOneTool and
#                 the tool's Version/Status/function 9 return what the template
#                 returns, then opens the NDA; Control-Open-Apple-Escape lists
#                 "Rosetta CDA".
set -e
ROOT=$(cd "$1" && pwd); BUILD=$(cd "$2" && pwd); DONOR=$3; OUT=$4
if [ -d "$DONOR" ]; then DONOR=$(cd "$DONOR" && pwd)
else DONOR=$(cd "$(dirname "$DONOR")" && pwd)/$(basename "$DONOR"); fi
ASM=$BUILD/apps/asmiigs/asmiigs
LINK=$BUILD/apps/linkiigs/linkiigs
DISK=$BUILD/apps/diskiigs/diskiigs
HERE=$ROOT/validation/templates
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd); cd "$OUT"

if [ -d "$DONOR" ]; then DDIR=$(cd "$DONOR" && pwd)
else rm -rf donor && mkdir donor && "$DISK" extract-all "$DONOR" donor --meta && DDIR=$OUT/donor; fi

build() {  # build NAME SOURCE TYPE
    "$ASM" "$2" -o "$1.omf" -I "$ROOT"
    "$LINK" "$1.omf" -o "$1" -t "$3"
    "$LINK" --verify "$1"
    python3 "$ROOT/scripts/omf_load_records.py" "$1"
}
echo "== build"
build SYS16 "$ROOT/templates/sys16/main.s" S16
build ROSNDA "$ROOT/templates/nda/main.s" NDA
build ROSCDA "$ROOT/templates/cda/main.s" CDA
build TOOL060 "$ROOT/templates/tool/main.s" TOL
build HOST "$HERE/tmplhost.s" S16

echo "== disk sys16.po"
python3 "$ROOT/validation/hwproof/mkdisk.py" "$DDIR" SYS16 sys16.json
rm -f sys16.po; "$DISK" build --manifest sys16.json -o sys16.po
"$DISK" verify --manifest sys16.json sys16.po

echo "== disk host.po"
python3 "$ROOT/validation/hwproof/mkdisk.py" "$DDIR" HOST host.json
python3 - host.json "$OUT" <<'PY'
import json, os, sys
path, out = sys.argv[1], sys.argv[2]
m = json.load(open(path))
m['files'] = [f for f in m['files'] if f['path'] != 'SYSTEM/DESK.ACCS/CONTROLPANEL']
for p, d, t in (('SYSTEM/DESK.ACCS/ROSNDA', 'ROSNDA', 'B8'),
                ('SYSTEM/DESK.ACCS/ROSCDA', 'ROSCDA', 'B9'),
                ('SYSTEM/TOOLS/TOOL060', 'TOOL060', 'BA')):
    m['files'].append({'path': p, 'data': os.path.join(out, d), 'type': t, 'aux': '0000'})
json.dump(m, open(path, 'w'), indent=1)
PY
rm -f host.po; "$DISK" build --manifest host.json -o host.po
"$DISK" verify --manifest host.json host.po

for f in sys16 host; do rm -f $f.2mg; "$DISK" convert $f.po $f.2mg; done
sha256sum SYS16 ROSNDA ROSCDA TOOL060 HOST sys16.2mg host.2mg
