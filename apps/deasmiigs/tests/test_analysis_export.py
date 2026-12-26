#!/usr/bin/env python3
"""The analysis passes have a consumer.  Ledger DSM-09.

Four passes -- constant propagation, type inference, switch/case detection and
stack-depth tracking -- ran on every disassembly, printed a report at verbosity
2 or 3, and then had their results destroyed.  Their query accessors had **no
caller anywhere outside the file that defined them**:

    constprop_get_state  constprop_get_value  constprop_is_const
    constprop_get_stats  type_infer_get       type_infer_get_confidence
    type_infer_get_stats switch_get_stats     switch_is_case_target
    stack_depth_get_stats

so the work was done and thrown away -- a human could read the report, nothing
could USE it.  That is this row's subject, and its acceptance was "wire it to a
consumer, or delete it and remove the option".

`--export-analysis` already existed and already emitted loops, functions and
call graphs for downstream tooling; the four analyses now emit beside them.

The assertions are about the accessors actually being *called and answering*,
not merely about the section existing:

  * every pass reports `available: true` and a plausible summary;
  * a program that loads a constant into X must show X known with its value --
    `constprop_is_const` / `constprop_get_value` returning something real is
    the difference between wiring a consumer and printing zeros;
  * an indexed-access program must produce a non-zero type-inference entry
    count, and a computed-jump program a non-zero switch count, so the two
    detectors are shown to be answering about THIS input;
  * the JSON must parse, because a section that emits malformed JSON is not a
    consumer -- it is a way to break every other consumer of the file.
"""
from __future__ import annotations

import argparse
import io
import json
import os
import subprocess
import sys
import tempfile

# LDX #0 / LDA $1000,X / STA $2000,X / INX / CPX #$10 / BNE / RTS
LOOP = bytes([0xA2, 0x00, 0xBD, 0x00, 0x10, 0x9D, 0x00, 0x20, 0xE8,
              0xE0, 0x10, 0xD0, 0xF5, 0x60])

# ASL A / TAX / JMP ($0806,X) / NOP / three dw entries / three RTS
SWITCH = bytes([0x0A, 0xAA, 0x7C, 0x06, 0x08, 0xEA,
                0x0C, 0x08, 0x0D, 0x08, 0x0E, 0x08,
                0x60, 0x60, 0x60])


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    if not os.path.exists(args.deasmiigs):
        print("SKIP: deasmiigs not present")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def analyse(name, blob):
            binp = os.path.join(td, name + ".bin")
            with open(binp, "wb") as fh:
                fh.write(blob)
            jsonp = os.path.join(td, name + ".json")
            r = subprocess.run(
                [args.deasmiigs, binp, "--cpu", "65816", "--format", "binary",
                 "--load", "0x0800", "--entry", "0x0800",
                 "-o", os.path.join(td, name + ".s"),
                 "--export-analysis", jsonp],
                capture_output=True, text=True, timeout=120)
            doc = None
            err = ""
            try:
                doc = json.load(io.open(jsonp, encoding="utf-8"))
            except (OSError, ValueError) as exc:
                err = str(exc)
            return r, doc, err

        r, doc, err = analyse("loop", LOOP)
        check("the export runs", r.returncode == 0, "rc=%d" % r.returncode)
        check("the JSON parses", doc is not None, err)
        if doc is None:
            print("\nFAIL: analysis_export - the export is not valid JSON")
            return 1

        a = doc.get("analyses")
        check("an `analyses` section exists", isinstance(a, dict), type(a))
        if not isinstance(a, dict):
            print("\nFAIL: analysis_export - no analyses section")
            return 1

        for pass_name in ("const_prop", "type_inference", "switch_case",
                          "stack_depth"):
            sec = a.get(pass_name)
            check("%s is present and available" % pass_name,
                  isinstance(sec, dict) and sec.get("available") is True,
                  sec if not isinstance(sec, dict) else sec.get("available"))

        # constprop actually answered about this program: `LDX #0` then `INX`
        # leaves X known.  Zeros here would mean the section was emitted
        # without the accessors being consulted.
        regs = a["const_prop"].get("registers", {})
        check("const_prop reports X as a known constant",
              isinstance(regs.get("X"), dict) and regs["X"].get("known") is True,
              regs)
        check("  ...with a value", "value" in regs.get("X", {}), regs.get("X"))

        # type inference answered: the indexed loads/stores are array accesses.
        ti = a["type_inference"]
        check("type_inference found entries for an indexed program",
              ti.get("entries", 0) > 0, ti.get("entries"))

        # stack depth answered: one RTS.
        sd = a["stack_depth"]
        check("stack_depth counted the return", sd.get("returns", 0) >= 1,
              sd.get("returns"))

        # switch detection answers about a computed jump, and not about the loop.
        check("switch_case reports none for a program with no switch",
              a["switch_case"].get("switches", -1) == 0,
              a["switch_case"].get("switches"))
        r2, doc2, err2 = analyse("switch", SWITCH)
        check("the switch program exports", r2.returncode == 0 and doc2,
              "rc=%d %s" % (r2.returncode, err2))
        if doc2:
            sc = doc2["analyses"]["switch_case"]
            check("  ...and switch_case finds one", sc.get("switches", 0) >= 1,
                  sc.get("switches"))
            check("  ...with cases", sc.get("total_cases", 0) > 0,
                  sc.get("total_cases"))

    print()
    if failures:
        print("FAIL: analysis_export - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: analysis_export - all four passes answer through "
          "--export-analysis")
    return 0


if __name__ == "__main__":
    sys.exit(main())
