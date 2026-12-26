#!/usr/bin/env python3
"""Gate the `--coverage` contract: execution evidence must change the output.

Ledger INT-12 / INT-13 / INT-14.

Why this test exists, and why its shape matters
-----------------------------------------------
`deasmiigs.h` states the contract: a coverage bitmap is "positive evidence
ONLY -- a byte absent from the bitmap is 'not proven code' for that run, never
'proven data'."  An earlier audit pass declared that contract upheld on the
strength of one experiment: feed an ALL-ZERO bitmap and observe byte-identical
output.  It is byte-identical, and the conclusion was still wrong, because
**that experiment cannot distinguish "contract upheld" from "the feature does
nothing at all"**.  Both produce the same observation.

It was the second one.  With a real 293-byte bitmap from a real emulator run,
the recovered source was byte-identical to the no-coverage run; and under the
documented `--cpu 6502` invocation the strict-CPU path actively re-marked
proven-executed bytes as data -- the exact inversion the contract forbids.

So every assertion below is written to fail if the feature goes inert again:

  POSITIVE  coverage must CHANGE the output, in a named way (a function that
            is only reachable at runtime is recovered as code, not DB).
  NEGATIVE  an all-zero bitmap must change NOTHING (the contract's safe
            direction -- but this is only meaningful alongside the positive
            case above, which is the whole lesson).
  LOUD      every malformed input must say something.  Four of them used to
            be silent or, worse, reported as success.
  REFUSE    requested evidence that cannot be parsed (unknown or future magic,
            a profile JSON, a malformed or truncated A2COV1) exits non-zero,
            unless --coverage-optional is given (LOOPA-14 / LOOPAUDIT A27).

The fixture is generated here rather than checked in: it is 64 bytes, and a
generated fixture cannot drift away from the assertions that describe it.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

# A 6502 program whose second function is reachable ONLY through an indirect
# jump.  The flow tracer necessarily stops at `JMP ($0006)` -- it cannot know
# the runtime value of the vector -- so $0820 is unreachable by static analysis
# and is emitted as data.  A real CPU has no such difficulty, which is exactly
# the gap execution coverage exists to close.
FIXTURE = bytearray(64)
FIXTURE[0x00:0x0B] = bytes([
    0xA9, 0x20,        # LDA #$20
    0x85, 0x06,        # STA $06
    0xA9, 0x08,        # LDA #$08
    0x85, 0x07,        # STA $07
    0x6C, 0x06, 0x00,  # JMP ($0006)   <- static analysis stops here
])
FIXTURE[0x20:0x26] = bytes([
    0xA9, 0x42,        # LDA #$42      <- only ever reached at runtime
    0x8D, 0x00, 0x04,  # STA $0400
    0x60,              # RTS
])

LOAD = 0x0800
COV_LO, COV_HI = 0x0800, 0x083F
EXECUTED = list(range(0x0800, 0x080B)) + list(range(0x0820, 0x0826))

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def a2cov1(path: Path, lo: int, hi: int, addrs, *, bitmap=True, truncate=None) -> Path:
    # When the caller is going to truncate anyway, do not materialise the full
    # bitmap first: a declared range of 0..$FFFFFFFF is 512 MB of bytearray.
    n = (hi - lo + 8) // 8
    if truncate is not None:
        n = min(n, truncate)
    bits = bytearray(n)
    for a in addrs:
        i = a - lo
        if i < 0 or i // 8 >= len(bits):
            continue   # bit falls past a deliberately truncated payload
        bits[i // 8] |= 1 << (i % 8)
    blob = b"A2COV1\x00\x00" + struct.pack("<II", lo, hi)
    if bitmap:
        blob += bytes(bits) if truncate is None else bytes(bits)[:truncate]
    path.write_bytes(blob)
    return path


def disasm(exe: str, binary: Path, out: Path, cov: Path | None, cpu: str = "6502",
           extra=()):
    if out.exists():
        out.unlink()   # a refused run must not be judged by a stale output
    cmd = [exe, str(binary), "--cpu", cpu, "--format", "binary",
           "--load", hex(LOAD), "--entry", hex(LOAD), "-o", str(out)]
    if cov is not None:
        cmd += ["--coverage", str(cov)]
    cmd += list(extra)
    r = subprocess.run(cmd, capture_output=True, text=True)
    return r, (out.read_text(encoding="utf-8", errors="replace") if out.exists() else "")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()

    exe = args.deasmiigs
    if not Path(exe).exists():
        print(f"FAIL: deasmiigs not found at {exe}")
        return 1

    tmp = Path(tempfile.mkdtemp(prefix="covtest_"))
    binary = tmp / "p.bin"
    binary.write_bytes(bytes(FIXTURE))

    print("POSITIVE -- execution evidence must change the recovered source")
    _, no_cov = disasm(exe, binary, tmp / "no.s", None)
    cov = a2cov1(tmp / "real.cov", COV_LO, COV_HI, EXECUTED)
    r_yes, yes_cov = disasm(exe, binary, tmp / "yes.s", cov)

    check("the runtime-only function is DATA without coverage",
          "$A9,$42" in no_cov and "lda  #$42" not in no_cov)
    check("the runtime-only function is CODE with coverage",
          "lda  #$42" in yes_cov and "sta  $0400" in yes_cov)
    check("coverage changes the output at all",
          no_cov != yes_cov,
          "identical output means the feature is inert -- ledger INT-12")
    check("the diagnostic reports bytes landing inside the image",
          "in image" in r_yes.stderr, r_yes.stderr.strip().splitlines()[-1:] or "")

    print("\nNEGATIVE -- absence of evidence must change nothing")
    zero = a2cov1(tmp / "zero.cov", COV_LO, COV_HI, [])
    _, zero_out = disasm(exe, binary, tmp / "zero.s", zero)
    check("an all-zero bitmap leaves the output unchanged",
          zero_out == no_cov,
          "'not proven code' must never become 'proven data'")

    print("\nINVERSION -- a proven byte must never be re-marked as data (INT-13)")
    # $EB (XBA) is a valid 65816 opcode and invalid on 6502.  Under --cpu 6502
    # the strict path used to silently call it data even when coverage proved
    # the CPU executed it.  "Invalid for the selected CPU" and "is data" are
    # different claims; only the first is true here.
    xba = bytearray(FIXTURE)
    xba[0x20:0x26] = bytes([0xEB, 0xEA, 0xEA, 0xEA, 0xEA, 0x60])
    xbin = tmp / "xba.bin"
    xbin.write_bytes(bytes(xba))
    r_x, _ = disasm(exe, xbin, tmp / "xba.s", cov, cpu="6502")
    check("a CPU-target conflict is reported, not silently resolved",
          "invalid for --cpu" in r_x.stderr or "coverage proves" in r_x.stderr,
          "must name the address and the opcode")

    print("\nLOUD -- every malformed input must say something (INT-14)")
    cases = [
        ("header with no bitmap",
         a2cov1(tmp / "hdr.cov", COV_LO, COV_HI, [], bitmap=False), "no bitmap"),
        ("truncated bitmap",
         a2cov1(tmp / "trunc.cov", COV_LO, COV_HI, EXECUTED, truncate=2), "truncated"),
        ("zero overlap with the image",
         a2cov1(tmp / "bank.cov", 0x7E0000, 0x7E003F, range(0x7E0000, 0x7E0010)), "NONE of"),
        # The header declares the absurd range; the payload is deliberately
        # truncated to 8 bytes.  Writing the real bitmap for 0..$FFFFFFFF is a
        # 512 MB file, which this test did until it filled a disk and failed for
        # a reason that had nothing to do with the contract under test.  What is
        # being checked is that deasmiigs rejects the declared range BEFORE
        # trying to allocate for it, so the short payload is if anything the
        # sharper input.
        ("absurd range (was a 512MB malloc)",
         a2cov1(tmp / "huge.cov", 0, 0xFFFFFFFF, [], truncate=8), "far larger"),
    ]
    for label, path, needle in cases:
        r, _ = disasm(exe, binary, tmp / "m.s", path)
        check(label, needle in r.stderr, r.stderr.strip().splitlines()[-1][:90]
              if r.stderr.strip() else "(silent)")

    bad = tmp / "bad.cov"
    bad.write_bytes(b"XXXXXXXX" + struct.pack("<II", COV_LO, COV_HI) + b"\xff" * 8)
    r, _ = disasm(exe, binary, tmp / "m.s", bad)
    check("bad magic", "not an A2COV1" in r.stderr)

    # LOOPA-14 / LOOPAUDIT A27.  INT-14 made these LOUD but left them exit 0,
    # so a format bump (A2COV3), or the fork's `cov counts write` profile JSON
    # handed over by mistake, was dropped with a warning while the run reported
    # success and the output carried no evidence.  Evidence the caller asked
    # for and that cannot be parsed is a hard error -- the way OMF input and
    # A2COV2 corruption already are -- unless --coverage-optional says the
    # caller is content to proceed without it.  A missing file was already
    # refused; it is listed so --coverage-optional is checked against it too.
    print("\nREFUSE -- unparseable requested evidence is an error (LOOPA-14 / A27)")
    fut = tmp / "fut.cov"
    fut.write_bytes(b"A2COV3\x00\x00" + struct.pack("<II", COV_LO, COV_HI) + b"\xff" * 8)
    prof = tmp / "prof.json"
    prof.write_text('{"schema": "a2profile-v1", "counts": {"000800": 1}}\n')
    inverted = tmp / "inv.cov"
    inverted.write_bytes(b"A2COV1\x00\x00" + struct.pack("<II", COV_HI, COV_LO))
    refuse = [
        ("unknown magic", bad, "not an A2COV1"),
        ("future magic A2COV3", fut, "A2COV3"),
        ("fork a2profile-v1 JSON", prof, "JSON"),
        ("inverted header range", inverted, "malformed coverage header"),
        ("header with no bitmap", tmp / "hdr.cov", "no bitmap"),
        ("truncated bitmap", tmp / "trunc.cov", "truncated"),
        ("absurd range", tmp / "huge.cov", "far larger"),
        ("missing file", tmp / "absent.cov", "cannot open"),
    ]
    for label, path, needle in refuse:
        r, text = disasm(exe, binary, tmp / "refused.s", path)
        check(label + ": non-zero exit", r.returncode != 0,
              f"rc={r.returncode}; stderr: {r.stderr.strip().splitlines()[-1:]}")
        check(label + ": names the file and the reason",
              needle in r.stderr and path.name in r.stderr,
              r.stderr.strip().splitlines()[-1][:120] if r.stderr.strip() else "(silent)")
        check(label + ": no recovered source written", text == "")
        r, text = disasm(exe, binary, tmp / "optional.s", path,
                         extra=["--coverage-optional"])
        check(label + ": --coverage-optional proceeds", r.returncode == 0,
              f"rc={r.returncode}")
        check(label + ": --coverage-optional still warns",
              needle in r.stderr and "Warning" in r.stderr)
        if label != "truncated bitmap":   # its readable head is still evidence
            check(label + ": --coverage-optional output carries no evidence",
                  text == no_cov)
    # --coverage-optional relaxes parsing only: usable evidence still works,
    # and a parsed file whose range misses the image is not a parse failure.
    r, text = disasm(exe, binary, tmp / "optreal.s", cov, extra=["--coverage-optional"])
    check("--coverage-optional leaves usable evidence in force",
          r.returncode == 0 and text == yes_cov)
    r, _ = disasm(exe, binary, tmp / "bank.s", tmp / "bank.cov")
    check("zero overlap is parsed evidence: warned, exit 0", r.returncode == 0
          and "NONE of" in r.stderr)

    print()
    if failures:
        print(f"FAIL: coverage contract - {len(failures)} assertion(s) failed: {failures}")
        return 1
    print("PASS: coverage contract - evidence changes the output, absence does not, "
          "and every malformed input is reported")
    return 0


if __name__ == "__main__":
    sys.exit(main())
