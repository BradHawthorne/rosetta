#!/usr/bin/env python3
"""linkiigs_load_file_records: a load file holds only records the loader takes.

ROS-3, 2026-12-16.  The hardware-proof app, linked with `-t $B3`, carried 22
GLOBAL ($E6) records, and GS/OS refused to launch it on a cold boot with
system error $110A (idBadRecordErr).  linkiigs now writes the load-file form
whenever -t names a load type ($B3-$BD).  This walks every record with a
parser that does not use liblink (scripts/omf_load_records.py) and fails on any
opcode other than END, DS, LCONST, RELOC, INTERSEG, cRELOC, cINTERSEG or SUPER:

1. the hardware-proof app and the four templates, linked as their build
   scripts link them;
2. every load file type, on the same object;
3. every OMF object in the build tree that links on its own, as S16;
4. controls: with no -t, and with -t OBJ, the output stays relinkable and
   keeps its GLOBAL records, so the walker is seen to catch them.
"""
import argparse, glob, importlib.util, os, shutil, subprocess, sys, tempfile

def load_walker(root):
    spec = importlib.util.spec_from_file_location(
        "omf_load_records", os.path.join(root, "scripts", "omf_load_records.py"))
    m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m); return m

def run(cmd, cwd, env=None):
    return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, env=env)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--build", required=True)
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    W = load_walker(a.root)
    fails = []
    def need_clean(path, what):
        bad = W.check(path)
        if bad: fails.append("%s: %s" % (what, "; ".join(bad[:3])))
    with tempfile.TemporaryDirectory() as d:
        r = run([a.asmiigs, os.path.join(a.root, "validation", "hwproof", "hwproof.s"),
                 "-o", "hw.omf", "-I", a.root], d)
        if r.returncode: print("FAIL: hwproof.s does not assemble\n" + r.stdout + r.stderr); return 1
        # 1. the app and the templates
        r = run([a.linkiigs, "hw.omf", "-o", "HW", "-t", "S16", "-at", "0xDB03"], d)
        if r.returncode: fails.append("hwproof link: " + r.stderr.strip())
        else: need_clean(os.path.join(d, "HW"), "hwproof -t S16")
        env = dict(os.environ, ROSETTA_HOME=a.root, ASMIIGS=a.asmiigs, LINKIIGS=a.linkiigs)
        for t in ("sys16", "nda", "cda", "tool"):
            td = os.path.join(d, "tpl_" + t)
            shutil.copytree(os.path.join(a.root, "templates", t), td)
            r = run(["sh", "build.sh"], td, env)
            out = os.path.join(td, t + ".out")
            if r.returncode or not os.path.exists(out):
                fails.append("template %s does not build: %s" % (t, (r.stdout + r.stderr).strip()[-300:]))
            else:
                need_clean(out, "template " + t)
        # 2. every load type
        for ty in ("S16", "RTL", "EXE", "PIF", "TIF", "NDA", "CDA", "TOL", "DVR", "LDF", "FST",
                   "$B3", "0xBD"):
            r = run([a.linkiigs, "hw.omf", "-o", "T", "-t", ty], d)
            if r.returncode: fails.append("-t %s: link failed: %s" % (ty, r.stderr.strip()[-200:])); continue
            need_clean(os.path.join(d, "T"), "-t " + ty)
        # 4. controls: relinkable output keeps its symbols
        for ctl in ([], ["-t", "OBJ"]):
            r = run([a.linkiigs, "hw.omf", "-o", "R"] + ctl, d)
            if r.returncode or not W.check(os.path.join(d, "R")):
                fails.append("control %s: expected a relinkable OMF with GLOBAL records" % (ctl or "no -t"))
        # 3. the build tree's objects
        linked = 0
        # Only folders the build writes (fixtures), not ones tests write while
        # this runs in parallel.
        objs = []
        for sub in ("libs/lib65816", "validation/wizardry_port", "stdlib"):
            objs += glob.glob(os.path.join(a.build, sub, "**", "*.omf"), recursive=True)
        for f in sorted(objs):
            r = run([a.linkiigs, f, "-o", "B", "-t", "S16"], d)
            if r.returncode: continue
            linked += 1
            need_clean(os.path.join(d, "B"), os.path.relpath(f, a.build))
        if linked < 50:
            fails.append("only %d build-tree objects linked on their own (expected 50 or more)" % linked)
    if fails:
        print("FAIL: %d load file(s) carry records the System Loader rejects:" % len(fails))
        for x in fails[:40]: print("  " + x)
        return 1
    print("PASS: linkiigs_load_file_records - hwproof, 4 templates, 13 load types and "
          "%d build-tree objects hold only loader records; relinkable controls keep GLOBAL" % linked)
    return 0

if __name__ == "__main__":
    sys.exit(main())
