#!/usr/bin/env python3
"""Opus 5.6 audit (v3.0.1): raw-binary disassembly must not treat the image as
an OMF segment.  Low-address operands (below the load address) were read as
segment offsets and named after labels at load+operand, so the reassembled
binary differed.

usage: test_opus_deasm_raw.py --deasmiigs PATH --asmiigs PATH
"""
import argparse
import os
import random
import subprocess
import sys
import tempfile

ap = argparse.ArgumentParser()
ap.add_argument("--deasmiigs", required=True)
ap.add_argument("--asmiigs", required=True)
a = ap.parse_args()
fails = 0


def check(label, ok, detail=""):
    global fails
    fails += not ok
    print(("PASS " if ok else "FAIL ") + label + ("" if ok else "  " + str(detail)))


def program(seed):
    rnd = random.Random(seed)
    b = bytearray()
    for _ in range(30):
        lo = rnd.randrange(0, 0x40)
        hi = rnd.randrange(0, 6)
        b += bytes([rnd.choice([0xAD, 0x8D, 0xAE, 0x8E]), lo, hi])
        if rnd.random() < 0.3:
            b += bytes([0x20, rnd.randrange(0, 0x90), 0x00])
    b += b"\x60"
    # spread some code so labels exist at low offsets too
    return bytes(b)


with tempfile.TemporaryDirectory() as td:
    for cpu in ("6502", "65C02", "65816"):
        for load in (0x2000, 0x6000, 0x8000):
            bad = []
            for seed in range(6):
                raw = program(seed * 7 + load)
                src = os.path.join(td, "in.bin")
                out = os.path.join(td, "out.s")
                back = os.path.join(td, "back.bin")
                for f in os.listdir(td):
                    if f.endswith(".dproj"):
                        os.remove(os.path.join(td, f))
                open(src, "wb").write(raw)
                r = subprocess.run([a.deasmiigs, "--format", "binary", "--cpu", cpu,
                                    "--load", hex(load), "-o", out, src],
                                   capture_output=True, text=True)
                if r.returncode != 0:
                    bad.append((seed, "deasm rc", r.stderr[-200:]))
                    continue
                text = open(out, errors="replace").read()
                r2 = subprocess.run([a.asmiigs, out, "-o", back, "--format", "bin", "--cpu", cpu],
                                    capture_output=True, text=True)
                got = open(back, "rb").read() if os.path.exists(back) else b""
                if r2.returncode != 0 or got != raw:
                    bad.append((seed, "roundtrip", r2.returncode, (r2.stdout + r2.stderr)[-200:]))
            check("%s raw binary at $%04X: 6 round trips byte-identical" % (cpu, load),
                  not bad, bad[:2])

    # explicit case from the audit
    raw = bytes([0xAD, 0x00, 0x02, 0x8D, 0x00, 0x04, 0x60])
    src = os.path.join(td, "small.bin")
    open(src, "wb").write(raw)
    r = subprocess.run([a.deasmiigs, "--format", "binary", "--cpu", "65816", "--load", "0x6000", src],
                       capture_output=True, text=True)
    lines = [l.strip().lower() for l in r.stdout.splitlines() if l.strip().lower().startswith(("lda", "sta"))]
    check("STA $0400 / LDA $0200 keep their low addresses at $6000",
          any(l.startswith("lda") and "$0200" in l for l in lines) and
          any(l.startswith("sta") and "$0400" in l for l in lines), lines)

print("failures:", fails)
sys.exit(1 if fails else 0)
