#!/usr/bin/env python3
"""A branch to another PROC of the same file is left to the linker (RELEXPR).  Ledger ASM-137.

asmiigs measured a branch into another PROC of its own source in the file's packed order
(codegen_flattened_pc) and wrote the displacement with no record.  That is right only if every
module between the two is linked.  MPW LinkIIGS module selection drops modules:

  QD/rects.asm iStdRect `bcc FrRect` (936-939): FrRect is a later PROC, past ERect (8 bytes);
    Patch2/makefile selects rects.asm.obj(...,ISTDRECT,FRRECT), not ERect.  Apple's TS2 has
    `bcc $0A` / `bcc $04`, ours `$12` / `$0C`: 8 bytes past FrRect.
  ControlMgr.asm pushrect2 `bra enter470`: past pushfontHandle (38 bytes), which Patch3's
    ControlMgr.asm.obj(...,PUSHRECT2,ENTER470,...) does not select.  Apple's TS3 has `bra $00`,
    ours `bra $26`.

The branch now also carries a RELEXPR naming its target (ASM-65's record, origin 1 for a
short branch, 2 for BRL), and the linker computes the displacement from where the target lands.
Size decisions are unchanged.

Checks (a.aii: First PROC `bcc Third` / `bra Third` / `brl Third`; Second PROC 8 bytes;
Third PROC; a plain private `Fourth PROC` reached the same way from Third):
  - the object carries a RELEXPR (origin 1) for each short branch, naming its target; the BRL
    keeps GSOS61-36's cINTERSEG;
  - linked whole (binary): each branch lands on its target, the image as before;
  - linked `a.omf(FIRST,THIRD,FOURTH)` (Second dropped): each branch still lands on its target;
  - a `bne` out of short range relaxes to `beq *+5 / brl`: the BRL carries GSOS61-36's cINTERSEG
    (as a written `brl` does, so a decompile reassembles to the same object), not a RELEXPR,
    and lands on its target whole and with the module between dropped.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SRC = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
       "First\t\tPROC\tEXPORT\n\t\tbcc\tThird\n\t\tbra\tThird\n\t\tbrl\tThird\n\t\trtl\n\t\tENDP\n"
       "Second\t\tPROC\tEXPORT\n\t\tlda\t#$5555\n\t\tlda\t#$5555\n\t\tnop\n\t\trtl\n\t\tENDP\n"
       "Third\t\tPROC\tEXPORT\n\t\tlda\t#$3333\n\t\tbne\tFourth\n\t\trtl\n\t\tENDP\n"
       "Fourth\t\tPROC\n\t\tlda\t#$4444\n\t\trtl\n\t\tENDP\n\t\tEND\n")

RELAX = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n"
         "Near\t\tPROC\tEXPORT\n\t\tbne\tFar\n\t\trtl\n\t\tENDP\n"
         "Big\t\tPROC\tEXPORT\n\t\tds\t200\n\t\tENDP\n"
         "Far\t\tPROC\tEXPORT\n\t\tlda\t#$7777\n\t\trtl\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def lands(img: bytes) -> list[str]:
    """Where First's bcc/bra/brl and Third's bne land, as 'ok'/'bad' per branch."""
    t3 = img.find(bytes.fromhex("a93333"))
    t4 = img.find(bytes.fromhex("a94444"))
    res = []
    # First: 90 dd / 80 dd / 82 llhh / 6B at offset 0.
    f = 0
    if len(img) < 8 or t3 < 0 or t4 < 0:
        return ["bad"] * 4
    d1 = img[f + 1] - 256 if img[f + 1] > 127 else img[f + 1]
    res.append("ok" if f + 2 + d1 == t3 else f"bad bcc->{f + 2 + d1}")
    d2 = img[f + 3] - 256 if img[f + 3] > 127 else img[f + 3]
    res.append("ok" if f + 4 + d2 == t3 else f"bad bra->{f + 4 + d2}")
    d3 = int.from_bytes(img[f + 5:f + 7], "little", signed=True)
    res.append("ok" if f + 7 + d3 == t3 else f"bad brl->{f + 7 + d3}")
    b = t3 + 3                                       # Third: lda #$3333 / bne Fourth
    d4 = img[b + 1] - 256 if img[b + 1] > 127 else img[b + 1]
    res.append("ok" if img[b] == 0xD0 and b + 2 + d4 == t4 else f"bad bne->{b + 2 + d4}")
    return res


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    asm, link, dump = (os.path.abspath(p) for p in (a.asmiigs, a.linkiigs, a.dumpiigs))
    with tempfile.TemporaryDirectory(prefix="asm-xproc-branch-") as tmp:
        with open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n") as f:
            f.write(SRC)
        r = subprocess.run([asm, "a.aii", "-o", "a.omf"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        d = subprocess.run([dump, "a.omf"], cwd=tmp, capture_output=True, text=True).stdout.splitlines()
        # dumpiigs prints a RELEXPR's label on the next line (`. PushLabel ($83) label=X`).
        rel = [(l, d[i + 1] if i + 1 < len(d) else "") for i, l in enumerate(d) if "RELEXPR" in l]
        names = [nxt.split("label=", 1)[1].strip() if "label=" in nxt else "?" for _, nxt in rel]
        # Ledger ASM-156: the BRL is a RELEXPR too (origin 2), not GSOS61-36's
        # 2-byte cINTERSEG, which the linker could tell from data only by the $82.
        short = [n for (l, _), n in zip(rel, names) if "origin=$00000001" in l]
        long_ = [n for (l, _), n in zip(rel, names) if "origin=$00000002" in l]
        check("three short-branch RELEXPRs, origin 1: Third, Third, Fourth",
              sorted(short) == ["Fourth", "Third", "Third"], str(names))
        check("the BRL is a RELEXPR, origin 2, naming Third (ASM-156)", long_ == ["Third"], str(names))
        check("no 2-byte cINTERSEG for the BRL", not any("cINTERSEG" in l and "size=2" in l for l in d))

        def linked(*objs):
            out = os.path.join(tmp, "out.bin")
            if os.path.exists(out):
                os.remove(out)
            r = subprocess.run([link, *objs, "--format", "binary", "-o", "out.bin"], cwd=tmp,
                               capture_output=True, text=True)
            return r, open(out, "rb").read() if r.returncode == 0 and os.path.isfile(out) else b""

        r, img = linked("a.omf")
        check("linked whole: every branch lands on its target", lands(img) == ["ok"] * 4,
              str(lands(img)) + " " + (r.stdout + r.stderr)[-120:])
        r, img = linked("a.omf(FIRST,THIRD,FOURTH)")
        check("Second dropped: every branch still lands on its target",
              r.returncode == 0 and bytes.fromhex("a95555") not in img and lands(img) == ["ok"] * 4,
              str(lands(img)) + " " + (r.stdout + r.stderr)[-160:] + " " + img.hex())

        # Out of short range: `bne Far` relaxes to `beq *+5 / brl Far`.  The BRL carries
        # the record a written `brl Far` gets (so a decompile's `brl Far` reassembles to
        # the same object): since ASM-156 a RELEXPR, origin 2.
        with open(os.path.join(tmp, "b.aii"), "w", encoding="ascii", newline="\n") as f:
            f.write(RELAX)
        r = subprocess.run([asm, "b.aii", "-o", "b.omf"], cwd=tmp, capture_output=True, text=True)
        db = subprocess.run([dump, "b.omf"], cwd=tmp, capture_output=True, text=True).stdout
        check("relaxed bne: one RELEXPR (origin 2) for the BRL, no cINTERSEG",
              r.returncode == 0 and db.count("RELEXPR") == 1 and "origin=$00000002" in db
              and "cINTERSEG" not in db, db[-300:])
        for objs in (("b.omf",), ("b.omf(NEAR,FAR)",)):
            r, img = linked(*objs)
            far = img.find(bytes.fromhex("a97777"))
            ok = r.returncode == 0 and len(img) >= 5 and img[0] == 0xF0 and img[2] == 0x82 and far > 0
            land = 5 + int.from_bytes(img[3:5], "little", signed=True) if ok else -1
            check(f"relaxed bne, {objs[0]}: the BRL lands on Far", ok and land == far,
                  f"brl->{land} Far at {far} " + (r.stdout + r.stderr)[-120:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
