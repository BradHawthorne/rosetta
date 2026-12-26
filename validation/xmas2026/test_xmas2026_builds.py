#!/usr/bin/env python3
"""CTest xmas2026_demo_builds (ROS-4): the Rosetta Christmas 2026 demo builds.

Runs validation/xmas2026/build_xmas2026.py (the portable driver that
build_xmas2026.sh forwards to), which fails on ANY assembler,
linker or reziigs warning and runs linkiigs --verify and
scripts/omf_load_records.py on every load file, then checks:

  * the four load files (XMAS S16, XMASNDA, TOOL061, XMASICONS) and the
    resource fork exist, and the disk carries them at their paths with their
    ProDOS types, SYSTEM/START and XMAS2026 with resource forks;
  * the resource fork has rMenuBar 1 under the Resource Manager's type $8008
    (the Types.r defect that killed the first boot) and rAlertString 1 ($8015);
  * the build is deterministic (a second build is byte-identical).

With ROSETTA_GSOS_DONOR set (your own GS/OS 6.0.1 disk image, or a directory
extracted from one) the disk is the bootable 800K one; otherwise it is the same
files on a blank non-bootable volume -- no Apple file is needed.
"""
import argparse
import hashlib
import os
import subprocess
import sys
import tempfile

ARTS = ["XMAS", "XMAS.rsrc", "XMASNDA", "TOOL061", "XMASICONS", "xmas2026.2mg"]


def sha(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--build", help="build directory (tool lookup fallback)")
    for t in ("asmiigs", "linkiigs", "reziigs", "diskiigs"):
        ap.add_argument("--" + t, help="exact tool path ($<TARGET_FILE:%s>)" % t)
    a = ap.parse_args()
    names = ("asmiigs", "linkiigs", "reziigs", "diskiigs")
    if not a.build and not all(getattr(a, t) for t in names):
        print("FAIL: give --build or all of --asmiigs --linkiigs --reziigs --diskiigs")
        return 1
    donor = os.environ.get("ROSETTA_GSOS_DONOR") or "none"
    if donor != "none" and not os.path.exists(donor):
        print("FAIL: ROSETTA_GSOS_DONOR=%s does not exist" % donor)
        return 1
    # Windows CI (ROS-6): run the Python driver directly instead of
    # "sh build_xmas2026.sh", and use the exact tool paths CMake passes
    # ($<TARGET_FILE:...>), so MSVC multi-config Release/Debug folders and
    # .exe suffixes need no guessing and no sh / MSYS path translation.
    sys.path.insert(0, os.path.join(a.root, "validation", "xmas2026"))
    import build_xmas2026  # noqa: E402
    script = os.path.join(a.root, "validation", "xmas2026", "build_xmas2026.py")
    tools = []
    try:
        for t in names:
            tools += ["--" + t, build_xmas2026.find_tool(a.build or "", t, getattr(a, t))]
    except build_xmas2026.BuildError as e:
        print("FAIL: %s" % e)
        return 1
    fails = []
    disk = tools[-1]
    with tempfile.TemporaryDirectory() as td:
        hashes = []
        for run in ("a", "b"):
            out = os.path.join(td, run)
            r = subprocess.run([sys.executable, script, a.root, a.build or os.getcwd(), donor, out, *tools], capture_output=True, text=True, timeout=110)
            if r.returncode != 0:
                print((r.stdout + r.stderr)[-3000:])
                print("FAIL: build_xmas2026.py exited %d" % r.returncode)
                return 1
            missing = [x for x in ARTS if not os.path.exists(os.path.join(out, x))]
            if missing:
                fails.append("missing artifacts: %s" % missing)
                break
            hashes.append({x: sha(os.path.join(out, x)) for x in ARTS if x != "xmas2026.2mg"})
        if not fails:
            out = os.path.join(td, "a")
            if hashes[0] != hashes[1]:
                fails.append("not deterministic: %s" % [k for k in hashes[0] if hashes[0][k] != hashes[1][k]])
            rs = open(os.path.join(out, "XMAS.rsrc"), "rb").read()
            if b"\x08\x80\x01\x00\x00\x00" not in rs:
                fails.append("XMAS.rsrc has no rMenuBar 1 under type $8008")
            if b"\x15\x80\x01\x00\x00\x00" not in rs:
                fails.append("XMAS.rsrc has no rAlertString 1 ($8015)")
            want = {"SYSTEM/START": ("B3", True), "XMAS2026": ("B3", True),
                    "SYSTEM/DESK.ACCS/XMAS.TELEMETRY": ("B8", False),
                    "SYSTEM/TOOLS/TOOL061": ("BA", False), "ICONS/XMAS.ICONS": ("CA", False)}
            for path, (typ, forked) in want.items():
                r = subprocess.run([disk, "stat", os.path.join(out, "xmas2026.2mg"), path],
                                   capture_output=True, text=True, timeout=60)
                txt = (r.stdout + r.stderr)
                low = txt.lower()
                if r.returncode != 0:
                    fails.append("%s not on the disk: %s" % (path, txt.strip()[:200]))
                    continue
                if ("$%s" % typ).lower() not in low and ("0x%s" % typ).lower() not in low and (" %s " % typ).lower() not in low:
                    fails.append("%s: type %s not reported: %s" % (path, typ, txt.strip()[:300]))
                has_rsrc = "storage: 0x5" in low and "rsrc fork eof" in low
                if forked != has_rsrc:
                    fails.append("%s: resource fork %s: %s" % (path, "missing" if forked else "unexpected",
                                                               txt.strip()[:300]))
    for f in fails:
        print("FAIL  " + f)
    if fails:
        return 1
    print("PASS: xmas2026 demo builds (%s disk), zero warnings, deterministic" %
          ("bootable donor" if donor != "none" else "blank-volume"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
