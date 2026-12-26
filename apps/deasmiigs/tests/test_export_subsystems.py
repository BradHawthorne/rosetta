#!/usr/bin/env python3
"""The analysis export labels subsystems correctly.  Ledger DSM-17.

`emit_hardware` carried a private 17-entry `subsys_names[]` in an order unrelated
to `iigs_subsystem_t`, and its loop was bounded at `i < 17`.  Both halves were
wrong, and they compounded:

  * **Every key was mislabelled.**  Index 0 is `IIGS_SUBSYS_UNKNOWN` and the
    table called it `"keyboard"`; index 1 is KEYBOARD, called `"video"`; index 3
    is DOC, called `"disk"`.  A consumer reading `"keyboard": 42` was handed the
    count of accesses the tool could not classify at all -- close to the worst
    possible mislabelling, because "unknown" is the one bucket a reader most
    needs to see honestly.
  * **The bound dropped ROM, VIDEO and LANGUAGE_CARD** (indices 17-19), so three
    real subsystems never appeared however busy they were.

`iigs_subsystem_name` (`hw/io_patterns.c:494`) had held a correct, complete,
enum-ordered table the whole time; the export simply did not use it.  Two tables
for one fact, and the one under test was the right one.

The fixture deliberately touches two of the three DROPPED subsystems, so a
regression to the old bound fails here rather than merely producing a shorter
report that still looks plausible.
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile

DEASM = os.environ.get("DEASMIIGS_BIN")

# LDA $C030  speaker
# LDA $C000  keyboard
# LDA $C007  SETINTCXROM   -> ROM            (index 17: was dropped)
# LDA $C080  LCBANK2       -> LANGUAGE_CARD  (index 19: was dropped)
# LDA $C029  NEWVIDEO      -> SHR
# RTS
IMAGE = bytes([
    0xAD, 0x30, 0xC0,
    0xAD, 0x00, 0xC0,
    0xAD, 0x07, 0xC0,
    0xAD, 0x80, 0xC0,
    0xAD, 0x29, 0xC0,
    0x60,
])

EXPECT = {"speaker", "keyboard", "rom", "language_card"}
# Keys the old table would have produced for these indices, which must NOT appear.
FORBID = {"video", "disk", "paddle", "printer", "mouse", "ram", "fpi", "doc_sound",
          "shr_video"}


def find(obj, key):
    if isinstance(obj, dict):
        if key in obj:
            return obj[key]
        for v in obj.values():
            r = find(v, key)
            if r is not None:
                return r
    elif isinstance(obj, list):
        for v in obj:
            r = find(v, key)
            if r is not None:
                return r
    return None


def main() -> int:
    if not DEASM or not os.path.exists(DEASM):
        print("SKIP: DEASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        binp = os.path.join(td, "hw.bin")
        with open(binp, "wb") as fh:
            fh.write(IMAGE)
        jsn = os.path.join(td, "hw.json")
        r = subprocess.run([DEASM, binp, "--cpu", "6502", "--format", "binary",
                            "--load", "0x0800", "--entry", "0x0800",
                            "--export-analysis", jsn,
                            "-o", os.path.join(td, "hw.s")],
                           capture_output=True, text=True, timeout=180)
        check("deasmiigs completes", r.returncode == 0,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr)[-150:]))
        try:
            with open(jsn, "r", encoding="utf-8", errors="replace") as fh:
                doc = json.load(fh)
        except Exception as exc:                                # noqa: BLE001
            check("the export is valid JSON", False, exc)
            return 1
        check("the export is valid JSON", True)

        subs = find(doc, "subsystems")
        check("the export has a subsystems object", isinstance(subs, dict), subs)
        if not isinstance(subs, dict):
            return 1
        got = set(subs)

        for k in sorted(EXPECT):
            check("subsystem %-14s is reported" % k, k in got, sorted(got))
        # The two that the `i < 17` bound made unreportable.
        check("  ...including ROM, which the old bound dropped", "rom" in got)
        check("  ...and LANGUAGE_CARD, likewise", "language_card" in got)

        bad = sorted(got & FORBID)
        check("no key from the mislabelled table appears", not bad, bad)

        # Sanity: the counts are per-access, so a five-access image cannot
        # report a subsystem more times than it has instructions.
        check("counts are plausible",
              all(isinstance(v, int) and 0 < v <= 8 for v in subs.values()),
              subs)

    print()
    if failures:
        print("FAIL: export_subsystems - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: export_subsystems - subsystems are named from the one real table")
    return 0


if __name__ == "__main__":
    sys.exit(main())
