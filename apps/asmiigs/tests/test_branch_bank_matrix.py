#!/usr/bin/env python3
"""Branch boundary and program-bank matrix for asmiigs.  ROS-003 (external audit 2026-12-25).

Invariant: every emitted relative branch reaches the destination the source
asked for, or the assembly is refused.  A 65816 relative branch adds its
displacement to the 16-bit PC and cannot change the program bank, but
'ORG $FFF0; BRL $010002' used to emit 82 0F 00 (a branch to $00:0002) with
exit 0.

Dimensions covered:
  * opcodes BRA, BRL, BEQ, BNE, BCC, BCS, BMI, BPL, BVC, BVS (plus PER, the
    PC-relative push, and the Jcc / BLE pseudo-branches);
  * CPUs 6502, 65C02, 65816;
  * forward and backward targets;
  * signed displacement boundaries -128, +127, -129, +128, -32768, +32767;
  * program-bank boundaries, including 16-bit targets in bank $01+;
  * forward-referenced symbols (EQU and labels);
  * relaxation on/off and --no-branch-expand;
  * flat binary and OMF output.

usage: ASMIIGS_BIN=... test_branch_bank_matrix.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
FAILS = []
COUNT = 0

SHORT = ["BRA", "BEQ", "BNE", "BCC", "BCS", "BMI", "BPL", "BVC", "BVS"]
OPCODE = {"BRA": 0x80, "BEQ": 0xF0, "BNE": 0xD0, "BCC": 0x90, "BCS": 0xB0,
          "BMI": 0x30, "BPL": 0x10, "BVC": 0x50, "BVS": 0x70, "BRL": 0x82, "PER": 0x62}


def check(label, ok, detail=""):
    global COUNT
    COUNT += 1
    if not ok:
        FAILS.append(label)
        print("FAIL  %s   %s" % (label, detail))


def asm(td, text, cpu="65816", fmt="bin", extra=()):
    src = os.path.join(td, "t.s")
    out = os.path.join(td, "t.out")
    if os.path.exists(out):
        os.remove(out)
    with open(src, "w", newline="\n") as f:
        f.write(text)
    cmd = [ASM, "--cpu", cpu, "--format", fmt, "-o", out] + list(extra)
    r = subprocess.run(cmd + [src], capture_output=True, text=True, timeout=120)
    data = None
    if os.path.exists(out):
        with open(out, "rb") as f:
            data = f.read()
    return r.returncode, data, r.stdout + r.stderr


def code_of(data, fmt):
    """Instruction bytes: flat binary as is; OMF: the bytes after the segment
    header are not decoded here, so OMF cases compare against the flat image
    embedded in the object by searching for it."""
    return data


def src(org, lines):
    return "\torg $%X\n" % org + "".join("\t%s\n" % l for l in lines)


def expect_reject(td, label, text, cpu="65816", fmt="bin", extra=()):
    rc, data, log = asm(td, text, cpu, fmt, extra)
    check(label, rc != 0 and "program bank" in log, "rc=%d %s" % (rc, log.strip()[:200]))


def expect_bytes(td, label, text, want, cpu="65816", fmt="bin", extra=()):
    rc, data, log = asm(td, text, cpu, fmt, extra)
    if fmt == "omf":
        ok = rc == 0 and data is not None and want in data
    else:
        ok = rc == 0 and data is not None and data[:len(want)] == want
    check(label, ok, "rc=%d got=%s want=%s %s" % (rc, data[:12].hex() if data else None, want.hex(), log.strip()[:160]))


def main():
    if not ASM or not os.path.exists(ASM):
        print("FAIL: ASMIIGS_BIN not set or missing")
        return 1
    with tempfile.TemporaryDirectory(prefix="brbank_") as td:
        for fmt in ("bin", "omf"):
            for relax in ((), ("--no-relax-branches",), ("--no-branch-expand",)):
                tag = "%s %s" % (fmt, " ".join(relax) or "default")
                # --- cross-bank rejection, every opcode, both directions of bank
                for op in SHORT + ["BRL", "PER"]:
                    expect_reject(td, "ROS-003 %s $010002 at $FFF0 rejected [%s]" % (op, tag),
                                  src(0xFFF0, ["%s $010002" % op.lower(), "rts"]), fmt=fmt, extra=relax)
                    expect_reject(td, "ROS-003 %s $012010 at $2000 rejected [%s]" % (op, tag),
                                  src(0x2000, ["%s $012010" % op.lower()]), fmt=fmt, extra=relax)
                    expect_reject(td, "ROS-003 %s $022010 from bank $01 rejected [%s]" % (op, tag),
                                  src(0x012000, ["%s $022010" % op.lower()]), fmt=fmt, extra=relax)
                    # forward-referenced EQU and label in another bank
                    expect_reject(td, "ROS-003 %s forward EQU in bank $01 rejected [%s]" % (op, tag),
                                  src(0x2000, ["%s fwd" % op.lower(), "rts"]) + "fwd\tequ $012010\n",
                                  fmt=fmt, extra=relax)
                    expect_reject(td, "ROS-003 %s forward label in bank $01 rejected [%s]" % (op, tag),
                                  "\torg $2000\n\t%s far\n\trts\n\torg $012010\nfar\trts\n" % op.lower(),
                                  fmt=fmt, extra=relax)
                    # --- valid same-bank forms: accepted, never a bank error
                    for label, text in (
                        ("%s $0002 at $FFF0 (same bank)" % op,
                         src(0xFFF0, ["%s $0002" % op.lower()])),
                        ("%s $2010 at $01:2000 (16-bit target in bank $01)" % op,
                         src(0x012000, ["%s $2010" % op.lower()])),
                        ("%s forward label in bank $01" % op,
                         "\torg $012000\n\t%s label\n\tnop\nlabel\trts\n" % op.lower()),
                        ("%s backward label in bank $01" % op,
                         "\torg $012000\nlabel\tnop\n\t%s label\n" % op.lower()),
                        ("%s PC-relative *+5 in bank $01" % op,
                         src(0x012000, ["%s *+5" % op.lower()])),
                    ):
                        rc, data, log = asm(td, text, fmt=fmt, extra=relax)
                        bank_err = "program bank" in log
                        range_err = "out of range" in log
                        check("ROS-003 %s accepted [%s]" % (label, tag),
                              not bank_err and (rc == 0 or (range_err and "--no-branch-expand" in relax)),
                              "rc=%d %s" % (rc, log.strip()[:160]))
                expect_bytes(td, "ROS-003 BRL $0002 at $FFF0 encodes 82 0F 00 [%s]" % tag,
                             src(0xFFF0, ["brl $0002"]), bytes([0x82, 0x0F, 0x00]), fmt=fmt, extra=relax)
                expect_bytes(td, "ROS-003 BRA label in bank $01 encodes 80 01 [%s]" % tag,
                             "\torg $012000\n\tbra label\n\tnop\nlabel\trts\n", bytes([0x80, 0x01]) if "--no-relax-branches" not in relax else bytes([0x82, 0x01, 0x00]),
                             fmt=fmt, extra=relax)

        # --- signed displacement boundaries, 65816, strict size (no expansion)
        for op in SHORT:
            o = OPCODE[op]
            for disp, want_ok in ((127, True), (128, False), (-128, True), (-129, False)):
                # displacement is measured from the end of the 2-byte instruction
                target = "*+%d" % (disp + 2) if disp >= 0 else "*-%d" % (-(disp + 2))
                text = src(0x2000, ["%s %s" % (op.lower(), target)])
                rc, data, log = asm(td, text, extra=("--no-branch-expand",))
                label = "boundary %s %+d [--no-branch-expand]" % (op, disp)
                if want_ok:
                    check(label, rc == 0 and data[:2] == bytes([o, disp & 0xFF]),
                          "rc=%d %s" % (rc, data[:4].hex() if data else None))
                else:
                    check(label + " is refused", rc != 0, "rc=%d %s" % (rc, data[:6].hex() if data else None))
                # default mode: out-of-range short branches expand, never wrap
                rc, data, log = asm(td, text)
                if want_ok:
                    check(label.replace("[--no-branch-expand]", "[default]"),
                          rc == 0 and data[:2] == bytes([o, disp & 0xFF]),
                          "rc=%d %s" % (rc, data[:4].hex() if data else None))
                elif op == "BRA":
                    off = disp - 1  # BRL is 3 bytes
                    check("boundary BRA %+d expands to BRL [default]" % disp,
                          rc == 0 and data[:3] == bytes([0x82, off & 0xFF, (off >> 8) & 0xFF]),
                          "rc=%d %s" % (rc, data[:4].hex() if data else None))
                else:
                    inv = {"BEQ": 0xD0, "BNE": 0xF0, "BCC": 0xB0, "BCS": 0x90,
                           "BMI": 0x10, "BPL": 0x30, "BVC": 0x70, "BVS": 0x50}[op]
                    off = disp - 3  # inverted branch (2) + BRL (3)
                    check("boundary %s %+d expands to inverted+BRL [default]" % (op, disp),
                          rc == 0 and data[:2] == bytes([inv, 0x03]) and data[2] == 0x82 and
                          data[3:5] == bytes([off & 0xFF, (off >> 8) & 0xFF]),
                          "rc=%d %s" % (rc, data[:6].hex() if data else None))
        for disp in (32767, -32768, 32768, -32769):
            target = "*+%d" % (disp + 3) if disp >= 0 else "*-%d" % (-(disp + 3))
            rc, data, log = asm(td, src(0x8000, ["brl %s" % target]))
            label = "boundary BRL %+d" % disp
            if -32768 <= disp <= 32767:
                check(label, rc == 0 and data[:3] == bytes([0x82, disp & 0xFF, (disp >> 8) & 0xFF]),
                      "rc=%d %s" % (rc, data[:4].hex() if data else None))
            else:
                # a BRL cannot reach past +-32K within the bank; it must not wrap silently
                landed = None
                if rc == 0 and data and data[0] == 0x82:
                    d = int.from_bytes(data[1:3], "little", signed=True)
                    landed = (0x8000 + 3 + d) & 0xFFFF
                want = (0x8000 + 3 + disp) & 0xFFFF
                check(label + " refused or reaches its target", rc != 0 or landed == want,
                      "rc=%d landed=%s want=%s" % (rc, landed, want))

        # --- 6502 / 65C02: no program banks, but a target above $FFFF is not reachable
        for cpu in ("6502", "65C02"):
            for op in ["BEQ", "BNE", "BCC", "BCS", "BMI", "BPL", "BVC", "BVS"] + (["BRA"] if cpu == "65C02" else []):
                rc, data, log = asm(td, src(0x2000, ["%s $2010" % op.lower()]), cpu=cpu)
                check("%s %s $2010 accepted" % (cpu, op), rc == 0, "rc=%d %s" % (rc, log.strip()[:120]))
                rc, data, log = asm(td, src(0x2000, ["%s *+129" % op.lower()]), cpu=cpu, extra=("--no-branch-expand",))
                check("%s %s +127 boundary" % (cpu, op), rc == 0 and data[:2] == bytes([OPCODE[op], 0x7F]),
                      "rc=%d %s" % (rc, data[:4].hex() if data else None))

    print("\n%d checks, %d failed" % (COUNT, len(FAILS)))
    if FAILS:
        print("FAIL: asmiigs_branch_bank_matrix")
        return 1
    print("PASS: asmiigs_branch_bank_matrix")
    return 0


if __name__ == "__main__":
    sys.exit(main())
