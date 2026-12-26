#!/usr/bin/env python3
"""hwproof_app_builds: the hardware-proof desktop app still builds.

validation/hwproof/hwproof.s is the "Hello from Rosetta" toolbox desktop app
that docs/guides/HARDWARE_PROOF.md puts on a bootable ProDOS disk for the
ROM 3 IIgs.  This keeps the Rosetta half of that recipe honest without any
Apple file: it assembles and links the app, checks the load file passes
linkiigs --verify and holds only loader records (segment Main), and
puts it on a blank 800K ProDOS volume as SYSTEM/START, file type $B3 (S16).
Booting it needs the owner's GS/OS image and hardware; see the guide.
"""
import argparse, hashlib, os, subprocess, sys, tempfile

def run(cmd, cwd):
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if p.returncode != 0:
        sys.stderr.write("FAIL: %s\n%s%s" % (" ".join(cmd), p.stdout, p.stderr))
        sys.exit(1)
    return p.stdout + p.stderr

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    for t in ("asmiigs", "linkiigs", "dumpiigs", "diskiigs"):
        ap.add_argument("--" + t, required=True)
    a = ap.parse_args()
    src = os.path.join(a.root, "validation", "hwproof", "hwproof.s")
    with tempfile.TemporaryDirectory() as d:
        out = run([a.asmiigs, src, "-o", "hwproof.omf", "-I", a.root], d)
        if "error" in out.lower():
            sys.stderr.write("FAIL: asmiigs reported an error:\n" + out)
            return 1
        out = run([a.linkiigs, "hwproof.omf", "-o", "HWPROOF",
                   "-t", "S16", "-at", "0xDB03"], d)
        if "error" in out.lower():
            sys.stderr.write("FAIL: linkiigs reported an error:\n" + out)
            return 1
        out = run([a.linkiigs, "--verify", "HWPROOF"], d)
        if "OMFCHECK PASS" not in out:
            sys.stderr.write("FAIL: linkiigs --verify:\n" + out)
            return 1
        out = run([sys.executable, os.path.join(a.root, "scripts", "omf_load_records.py"),
                   "HWPROOF"], d)
        if "seg 1 Main" not in out or "ILLEGAL" in out:
            sys.stderr.write("FAIL: HWPROOF records:\n" + out)
            return 1
        data = open(os.path.join(d, "HWPROOF"), "rb").read()
        run([a.diskiigs, "create", "hw.po", "1600", "HWPROOF"], d)
        run([a.diskiigs, "mkdir", "hw.po", "SYSTEM"], d)
        run([a.diskiigs, "add", "hw.po", "HWPROOF", "SYSTEM/START", "B3"], d)
        st = run([a.diskiigs, "stat", "hw.po", "SYSTEM/START"], d)
        if "Type: 0xB3" not in st or "Size: %d" % len(data) not in st:
            sys.stderr.write("FAIL: SYSTEM/START stat:\n" + st)
            return 1
        print("PASS: HWPROOF %d bytes sha256 %s, on disk as SYSTEM/START $B3"
              % (len(data), hashlib.sha256(data).hexdigest()))
    return 0

if __name__ == "__main__":
    sys.exit(main())
