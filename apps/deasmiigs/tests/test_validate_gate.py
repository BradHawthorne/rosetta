#!/usr/bin/env python3
"""`--validate` must actually validate.  Ledger DSM-02 (and TST-06 coverage).

`val_is_omf()` read the OMF version from header offset **14**.  Offset 14 is
NUMLEN and offset 15 is VERSION -- as the canonical reader uses
(`libs/lib65816/src/omf.c:1792-1793`) and the writer emits (`hdr[14] = 4`).
The version test against {1,2} therefore always failed, and the round-trip gate
rejected **every OMF this toolchain produces**.

Three things conspired to hide it:

  * the rejection printed "Skipped: Not a valid OMF file", so a reader concluded
    the input was out of scope rather than that the gate was broken;
  * `--validate-json` reported `"content_verified": true` on that same run,
    having compared nothing;
  * no CTest exercised `--validate` at all.

The sharpest assertion here is the offset pin: corrupting byte 15 must be
rejected as not-OMF, and corrupting byte 14 must NOT be -- it is a different
field.  A build reading the wrong offset fails that pair in both directions,
which no amount of "it round-trips" coverage would catch.
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    for t in ("asmiigs", "deasmiigs"):
        if not Path(getattr(args, t)).exists():
            print(f"SKIP: {t} not present")
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="dsm02_"))

    def run(exe, *a):
        return subprocess.run([exe, *a], capture_output=True, text=True, cwd=tmp)

    def validate(*a):
        return run(args.deasmiigs, *a, "--validate")

    def validate_json(*a):
        r = run(args.deasmiigs, *a, "--validate", "--validate-json")
        try:
            return r.returncode, json.loads(r.stdout)
        except json.JSONDecodeError:
            return r.returncode, {}

    src = ("        LONGA OFF\n        LONGI OFF\n"
           "TSEG    START\n        SEP   #$30\n        LDA   #$01\n"
           "        STA   $C000\n        RTS\n        END\n")
    (tmp / "t.s").write_text(src)
    r = run(args.asmiigs, "t.s", "-o", "t.omf")
    if r.returncode != 0:
        print(f"FAIL: assembling the fixture -> rc={r.returncode}\n{r.stdout}{r.stderr}")
        return 1
    omf = (tmp / "t.omf").read_bytes()

    print("DSM-02: a real asmiigs OMF is accepted and actually compared")
    r = validate("t.omf", "--native")
    check("round-trip exits 0", r.returncode == 0, f"rc={r.returncode}")
    check("and is not reported as a skip", "Skipped" not in r.stdout,
          [l for l in r.stdout.splitlines() if "Skipped" in l][:1])
    rc, j = validate_json("t.omf", "--native")
    check("json says PASS", j.get("status") == "PASS", j.get("status"))
    check("json says content was compared", j.get("content_compared") is True)
    check("json says content was verified", j.get("content_verified") is True)

    print("\nAssembler discovery: relocated sibling tools outside the working directory")
    tool_dir = tmp / "tools with spaces"
    tool_dir.mkdir()
    suffix = ".exe" if os.name == "nt" else ""
    for name in ("asmiigs", "deasmiigs"):
        shutil.copy2(getattr(args, name), tool_dir / (name + suffix))
    isolated_env = dict(os.environ)
    if os.name != "nt":
        # Dynamic libraries still come from the system loader; no assembler is
        # discoverable on PATH or in the cwd. Windows retains its DLL PATH.
        isolated_env["PATH"] = ""
    isolated = subprocess.run(
        [str(tool_dir / ("deasmiigs" + suffix)), "t.omf", "--native",
         "--validate", "--validate-json"], cwd=tmp, env=isolated_env,
        capture_output=True, text=True)
    try:
        isolated_result = json.loads(isolated.stdout)
    except json.JSONDecodeError:
        isolated_result = {}
    check("relocated sibling assembler is used", isolated.returncode == 0,
          isolated.stderr or str(isolated_result.get("status")))
    check("relocated validation compares content",
          isolated_result.get("status") == "PASS"
          and isolated_result.get("content_compared") is True
          and isolated_result.get("content_verified") is True)

    print("\nDSM-02: the version byte is offset 15, not 14")
    bad15 = bytearray(omf); bad15[15] = 9
    (tmp / "bad15.omf").write_bytes(bad15)
    rc, j = validate_json("bad15.omf")
    check("a bad VERSION at +15 is rejected as not-OMF",
          j.get("status") == "FAIL_NOT_OMF", j.get("status"))
    check("  ...and exits non-zero", rc != 0, f"rc={rc}")

    bad14 = bytearray(omf); bad14[14] = 9
    (tmp / "bad14.omf").write_bytes(bad14)
    rc, j = validate_json("bad14.omf")
    check("a bad NUMLEN at +14 is NOT an OMF-identity failure",
          j.get("status") != "FAIL_NOT_OMF", j.get("status"))

    print("\nDSM-02: a rejection reports a failure, and claims no verification")
    (tmp / "junk.bin").write_bytes(b"this is not an OMF file, padded past 48 bytes ........")
    r = validate("junk.bin")
    check("non-OMF input exits non-zero", r.returncode != 0, f"rc={r.returncode}")
    check("  ...and says FAILED, not Skipped",
          "VALIDATION FAILED" in r.stdout and "Skipped" not in r.stdout)
    rc, j = validate_json("junk.bin")
    check("  ...and does not claim content_verified",
          j.get("content_verified") is False, j.get("content_verified"))
    check("  ...and does not claim content_compared",
          j.get("content_compared") is False, j.get("content_compared"))

    print("\nDSM-02: an empty input cannot pass")
    (tmp / "empty.bin").write_bytes(b"")
    for mode in (["--format", "binary", "--load", "0x0800"], []):
        r = validate("empty.bin", *mode)
        check(f"empty input exits non-zero ({'binary' if mode else 'omf'} mode)",
              r.returncode != 0, f"rc={r.returncode}")

    print("\nDSM-02: a size mismatch is a failure with both sizes named")
    # 65816 bytes that re-assemble to a different length are DSM-01's business;
    # here the only claim is that when the sizes differ, the gate says so.
    (tmp / "trunc.omf").write_bytes(omf[:20])
    r = validate("trunc.omf")
    check("a truncated OMF exits non-zero", r.returncode != 0, f"rc={r.returncode}")

    print()
    if failures:
        print(f"FAIL: validate_gate - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: validate_gate - the round-trip gate accepts, compares, and reports")
    return 0


if __name__ == "__main__":
    sys.exit(main())
