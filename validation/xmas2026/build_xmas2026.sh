#!/bin/sh
# build_xmas2026.sh - build the Rosetta Christmas 2026 showcase disk (ROS-4)
# with nothing but the Rosetta v3 tools.
#
#   build_xmas2026.sh ROSETTA_ROOT BUILD_DIR DONOR OUT_DIR
#
# The steps live in build_xmas2026.py (portable; CTest xmas2026_demo_builds
# runs it directly with the exact tool paths); this script forwards to it.
# Tools are found under BUILD_DIR, including the MSVC Release/Debug folders.
#
#   DONOR  YOUR OWN GS/OS 6.0.1 system disk image (.po/.2mg), or a directory
#          already made from one with  diskiigs extract-all IMAGE DIR --meta,
#          or "none": the same files at the same paths on a blank,
#          NON-bootable ProDOS volume (what CTest xmas2026_demo_builds checks
#          when no donor is configured; no Apple file is needed for it).
#
# Load files (each must assemble and link with ZERO warnings, pass
# linkiigs --verify and scripts/omf_load_records.py):
#   XMAS      S16  xmas.s + xmas.r (reziigs resource fork): Acts 2-4
#   XMASNDA   NDA  xmasnda.s: the floating Telemetry desk accessory (Act 1)
#   TOOL061   TOL  xmastool.s: DOC music, telemetry, Act 4 demoscene kernel
#   XMASICONS $CA  xmasicons.s (asmiigs --format bin): the Finder icon
#
# Disk xmas2026.po/.2mg (volume ROSETTA.XMAS, 800K, bootable):
#   SYSTEM/START                 XMAS (data + resource fork), the Finder kept
#   XMAS2026                     XMAS again, at the root, under its own icon
#   SYSTEM/DESK.ACCS/XMAS.TELEMETRY  XMASNDA ($B8; CONTROLPANEL left off, so
#                                it is NDA 1 -- Open-Apple-T in the Finder)
#   SYSTEM/TOOLS/TOOL061         TOOL061 ($BA)
#   ICONS/XMAS.ICONS             XMASICONS ($CA)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
for cand in python3 python; do
    if command -v "$cand" >/dev/null 2>&1 && "$cand" -c "import sys; sys.exit(sys.version_info[0] != 3)" >/dev/null 2>&1; then
        exec "$cand" "$HERE/build_xmas2026.py" "$@"
    fi
done
echo "FAIL: no working Python 3 interpreter (tried python3, python)" >&2
exit 1
