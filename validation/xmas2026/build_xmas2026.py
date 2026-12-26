#!/usr/bin/env python3
"""build_xmas2026.py - build the Rosetta Christmas 2026 showcase disk (ROS-4)
with nothing but the Rosetta v3 tools.  Portable Python driver used by CTest
xmas2026_demo_builds on every platform (no sh, no MSYS path translation) and
by build_xmas2026.sh, which forwards to it.

  build_xmas2026.py ROOT BUILD DONOR OUT
      [--asmiigs P] [--linkiigs P] [--reziigs P] [--diskiigs P]

  DONOR  YOUR OWN GS/OS 6.0.1 system disk image (.po/.2mg), or a directory
         already made from one with  diskiigs extract-all IMAGE DIR --meta,
         or "none": the same files at the same paths on a blank,
         NON-bootable ProDOS volume (what CTest xmas2026_demo_builds checks
         when no donor is configured; no Apple file is needed for it).

  The tool options (CTest passes $<TARGET_FILE:...>) name the executables
  exactly.  Without them each tool is looked up under BUILD: apps/<t>/<t>,
  apps/<t>/<t>.exe, and the multi-config subdirectories
  apps/<t>/{Release,RelWithDebInfo,MinSizeRel,Debug}/<t>.exe (MSVC).

Load files (each must assemble and link with ZERO warnings, pass
linkiigs --verify and scripts/omf_load_records.py):
  XMAS      S16  xmas.s + xmas.r (reziigs resource fork): Acts 2-4
  XMASNDA   NDA  xmasnda.s: the floating Telemetry desk accessory (Act 1)
  TOOL061   TOL  xmastool.s: DOC music, telemetry, Act 4 demoscene kernel
  XMASICONS $CA  xmasicons.s (asmiigs --format bin): the Finder icon

Disk xmas2026.po/.2mg (volume ROSETTA.XMAS, 800K, bootable):
  SYSTEM/START                 XMAS (data + resource fork), the Finder kept
  XMAS2026                     XMAS again, at the root, under its own icon
  SYSTEM/DESK.ACCS/XMAS.TELEMETRY  XMASNDA ($B8; CONTROLPANEL left off, so
                               it is NDA 1 -- Open-Apple-T in the Finder)
  SYSTEM/TOOLS/TOOL061         TOOL061 ($BA)
  ICONS/XMAS.ICONS             XMASICONS ($CA)
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys

DIAG = re.compile(r"warning|error", re.I)
BENIGN = re.compile(r"0 error\(s\), 0 warning\(s\)")


class BuildError(Exception):
    pass


def find_tool(build, name, given):
    if given:
        if not os.path.isfile(given):
            raise BuildError("--%s %s does not exist" % (name, given))
        return os.path.abspath(given)
    d = os.path.join(build, "apps", name)
    for sub in ("", "Release", "RelWithDebInfo", "MinSizeRel", "Debug"):
        for exe in (name, name + ".exe"):
            p = os.path.join(d, sub, exe) if sub else os.path.join(d, exe)
            if os.path.isfile(p):
                return os.path.abspath(p)
    raise BuildError("cannot find %s under %s (pass --%s)" % (name, d, name))


def run(cmd, out, log=None, cwd=None):
    """Run cmd; output goes to OUT/log when log is given.  Returns text."""
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, timeout=300)
    text = r.stdout.decode("utf-8", "replace") + r.stderr.decode("utf-8", "replace")
    if log:
        with open(os.path.join(out, log), "wb") as fh:
            fh.write(r.stdout + r.stderr)
    if r.returncode != 0:
        sys.stdout.write(text)
        raise BuildError("%s exited %d" % (os.path.basename(cmd[0]), r.returncode))
    return text


def clean(out, log):
    """Fail on any warning or error the tool printed."""
    with open(os.path.join(out, log), "r", encoding="utf-8", errors="replace") as fh:
        lines = fh.read().splitlines()
    if any(DIAG.search(l) and not BENIGN.search(l) for l in lines):
        sys.stdout.write("\n".join(lines) + "\n")
        raise BuildError("diagnostics in %s" % log)


def build(a):
    root, donor = a.root, a.donor
    here = os.path.join(root, "validation", "xmas2026")
    py = sys.executable
    os.makedirs(a.out, exist_ok=True)
    o = os.path.abspath(a.out)

    if donor == "none":
        ddir = None
    elif os.path.isdir(donor):
        ddir = os.path.abspath(donor)
    else:
        d = os.path.join(o, "donor")
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
        run([a.diskiigs, "extract-all", os.path.abspath(donor), d, "--meta"], o)
        ddir = d

    print("== generate")
    run([py, os.path.join(here, "gen_xmasdata.py"), o], o)
    run([py, os.path.join(here, "gen_xmasicon.py"), o], o)

    def one(name, source, typ):
        run([a.asmiigs, source, "-o", name + ".omf", "-I", root, "-I", o, "-I", here],
            o, name + ".asm.log", cwd=o)
        clean(o, name + ".asm.log")
        run([a.linkiigs, name + ".omf", "-o", name, "-t", typ], o, name + ".link.log", cwd=o)
        clean(o, name + ".link.log")
        sys.stdout.write(run([a.linkiigs, "--verify", name], o, cwd=o))
        sys.stdout.write(run([py, os.path.join(root, "scripts", "omf_load_records.py"), name], o, cwd=o))

    print("== build")
    one("TOOL061", os.path.join(here, "xmastool.s"), "TOL")
    one("XMASNDA", os.path.join(here, "xmasnda.s"), "NDA")
    one("XMAS", os.path.join(here, "xmas.s"), "S16")
    run([a.reziigs, "--strict", "-I", os.path.join(root, "apps", "reziigs", "includes"),
         "-I", o, "-o", "XMAS.rsrc", os.path.join(here, "xmas.r")], o, "rez.log", cwd=o)
    clean(o, "rez.log")
    run([a.asmiigs, "--format", "bin", "xmasicons.s", "-o", "XMASICONS"], o, "icons.log", cwd=o)
    clean(o, "icons.log")

    print("== disk xmas2026.po")
    manifest = os.path.join(o, "xmas2026.json")
    if ddir is None:
        m = {"volume": "X", "blocks": 1600, "bootable": False,
             "files": [{"path": "SYSTEM/START", "data": os.path.join(o, "XMAS").replace("\\", "/"),
                        "type": "B3", "aux": "DB03"}]}
    else:
        run([py, os.path.join(root, "validation", "hwproof", "mkdisk.py"), ddir, "XMAS", manifest], o)
        with open(manifest) as fh:
            m = json.load(fh)
    m["volume"] = "ROSETTA.XMAS"
    # The demo's files do not fit beside the whole donor system: leave off the
    # Control Panel NDA (so XMAS.TELEMETRY is NDA 1), its CDEVs, AppleShare's
    # EASYMOUNT and the 5.25 driver.
    drop = ("SYSTEM/DESK.ACCS/CONTROLPANEL", "SYSTEM/CDEVS/", "SYSTEM/SYSTEM.SETUP/EASYMOUNT",
            "SYSTEM/DRIVERS/APPLEDISK5.25")
    m["files"] = [f for f in m["files"]
                  if not any(f["path"] == d or (d.endswith("/") and f["path"].startswith(d)) for d in drop)]
    for f in m["files"]:
        if f["path"] == "SYSTEM/START":
            f["rsrc"] = os.path.join(o, "XMAS.rsrc")
    for p, d, t, a2 in (("XMAS2026", "XMAS", "B3", "0000"),
                        ("SYSTEM/DESK.ACCS/XMAS.TELEMETRY", "XMASNDA", "B8", "0000"),
                        ("SYSTEM/TOOLS/TOOL061", "TOOL061", "BA", "0000"),
                        ("ICONS/XMAS.ICONS", "XMASICONS", "CA", "0000")):
        e = {"path": p, "data": os.path.join(o, d), "type": t, "aux": a2}
        if d == "XMAS":
            e["rsrc"] = os.path.join(o, "XMAS.rsrc")
        m["files"].append(e)
    with open(manifest, "w") as fh:
        json.dump(m, fh, indent=1)
    for f in ("xmas2026.po", "xmas2026.2mg"):
        if os.path.exists(os.path.join(o, f)):
            os.remove(os.path.join(o, f))
    sys.stdout.write(run([a.diskiigs, "build", "--manifest", "xmas2026.json", "-o", "xmas2026.po"], o, cwd=o))
    sys.stdout.write(run([a.diskiigs, "verify", "--manifest", "xmas2026.json", "xmas2026.po"], o, cwd=o))
    sys.stdout.write(run([a.diskiigs, "convert", "xmas2026.po", "xmas2026.2mg"], o, cwd=o))
    for f in ("TOOL061", "XMASNDA", "XMAS", "XMAS.rsrc", "XMASICONS", "xmas2026.2mg"):
        with open(os.path.join(o, f), "rb") as fh:
            print("%s  %s" % (hashlib.sha256(fh.read()).hexdigest(), f))


def main():
    ap = argparse.ArgumentParser(description="build the Rosetta Christmas 2026 showcase disk")
    ap.add_argument("root")
    ap.add_argument("build")
    ap.add_argument("donor")
    ap.add_argument("out")
    for t in ("asmiigs", "linkiigs", "reziigs", "diskiigs"):
        ap.add_argument("--" + t)
    a = ap.parse_args()
    try:
        a.root = os.path.abspath(a.root)
        a.build = os.path.abspath(a.build)
        for t in ("asmiigs", "linkiigs", "reziigs", "diskiigs"):
            setattr(a, t, find_tool(a.build, t, getattr(a, t)))
        build(a)
    except BuildError as e:
        print("FAIL: %s" % e)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
