#!/usr/bin/env python3
"""A `.dproj` must survive load-and-save unchanged.  Ledger DSM-18 and DSM-19.

  * DSM-19.  Only `address`, `user_name` and `comment` were parsed, while
    `filename`, `original_name` and `type_hint` were WRITTEN and never read --
    and an annotation carrying only the latter two was then dropped outright,
    which is exactly what disasm.c writes for a typed-but-unnamed address.
    `address` was read with the JSON *string* parser, so a bare number (what
    every other JSON producer emits) parsed as 0.  And the field loop tested
    `*p != '}'` BEFORE skipping whitespace, so with a pretty-printed file it
    stepped over the closing brace and swallowed the following annotations'
    fields into the current one: **three annotations loaded as one**.

  * DSM-18.  The writer escaped only `" \\ \\n \\r \\t` and passed every other
    control character through raw -- invalid JSON, so a re-saved `.dproj` failed
    `json.load` with "Invalid control character".  The decoder handled `\\b` and
    `\\f` that the writer never emitted, and mangled `\\uXXXX` (`caf\\u00e9`
    loaded as `cafu00e9`) even though `compare.c` and `inspect.c` emit `\\uXXXX`
    and `project_import_json()` runs the same parser over external JSON.

The fixture is written the way an external tool writes JSON -- numeric
addresses, `\\uXXXX` escapes, a control character -- because that is the input
both defects mishandled.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

LOAD = 0x0800


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    if not Path(args.deasmiigs).exists():
        print("SKIP: deasmiigs not present")
        return 0

    tmp = Path(tempfile.mkdtemp(prefix="dsm1819_"))
    binary = tmp / "t.bin"
    binary.write_bytes(bytes([0xEA] * 8 + [0x60]))
    proj = tmp / "t.bin.dproj"

    failures: list[str] = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    fixture = {
        "tool": "external",
        "annotations": [
            {"address": 2048, "user_name": "n_a",
             "comment": "café — bellend"},
            {"address": 2049, "user_name": "n_b", "comment": "c2"},
            {"address": 2050, "type_hint": "word",
             "original_name": "auto_0802"},
        ],
    }
    proj.write_text(json.dumps(fixture, indent=2, ensure_ascii=True),
                    encoding="utf-8")

    def run():
        return subprocess.run(
            [args.deasmiigs, str(binary), "--cpu", "6502", "--format", "binary",
             "--load", hex(LOAD), "--entry", hex(LOAD), "--clean",
             "-o", str(tmp / "t.s")],
            capture_output=True, text=True, cwd=tmp)

    r = run()
    out = r.stdout + r.stderr
    check("all three annotations load", "3 annotations" in out,
          [l for l in out.splitlines() if "Auto-loaded" in l][:1])

    try:
        saved = json.loads(proj.read_text(encoding="utf-8"))
        valid = True
    except Exception as exc:                     # noqa: BLE001
        saved = {}
        valid = False
        print("     json error: %s" % exc)
    check("the re-saved .dproj is valid JSON", valid)

    anns = {a.get("address"): a for a in saved.get("annotations", [])}
    check("all three survive the save", len(anns) == 3, sorted(anns))
    a0 = anns.get("0x000800", {})
    check("a \\uXXXX escape decodes to UTF-8",
          "café" in (a0.get("comment") or ""), repr(a0.get("comment")))
    check("  ...and the control character survives",
          "" in (a0.get("comment") or ""), repr(a0.get("comment")))
    a2 = anns.get("0x000802", {})
    check("a type_hint-only annotation is NOT dropped",
          a2.get("type_hint") == "word" and a2.get("original_name") == "auto_0802",
          [a2.get("type_hint"), a2.get("original_name")])

    # save -> load -> save must be a fixed point
    first = json.loads(proj.read_text(encoding="utf-8"))
    run()
    second = json.loads(proj.read_text(encoding="utf-8"))
    for d in (first, second):
        d.get("meta", {}).pop("modified", None)
        for f in d.get("files", []):
            f.pop("last_analyzed", None)
    check("save-load-save is a fixed point", first == second)

    # ------------------------------------------------------------------
    # `--project FILE` must SAVE to FILE.  Ledger DSM-19, second half.
    #
    # The option's help says "Load/create project file for annotations" and it
    # only ever loaded: the save path unconditionally built `<input>.dproj`, so
    # a user who named a project had their work written to a sidecar they never
    # asked for while the file they passed was left untouched.  The load half
    # worked, which is what made the option look functional -- a round trip
    # through `--project` lost every edit, silently, with rc 0.
    # ------------------------------------------------------------------
    named_dir = Path(tempfile.mkdtemp(prefix="dsm19_named_"))
    named_bin = named_dir / "t.bin"
    named_bin.write_bytes(binary.read_bytes())
    named_proj = named_dir / "chosen.dproj"
    sidecar = named_dir / "t.bin.dproj"

    def run_named():
        return subprocess.run(
            [args.deasmiigs, str(named_bin), "--cpu", "6502", "--format", "binary",
             "--load", hex(LOAD), "--entry", hex(LOAD), "--clean",
             "--project", str(named_proj), "-o", str(named_dir / "t.s")],
            capture_output=True, text=True, cwd=named_dir)

    rn = run_named()
    check("--project run succeeds", rn.returncode == 0,
          (rn.stdout + rn.stderr)[:200])
    check("--project FILE is written", named_proj.exists())
    check("...and no unrequested <input>.dproj sidecar appears",
          not sidecar.exists())

    # An edit made in the named project must survive the next run through it --
    # which is the whole point of "load/create".
    if named_proj.exists():
        doc = json.loads(named_proj.read_text(encoding="utf-8"))
        doc.setdefault("annotations", []).append(
            {"address": "0x000800", "user_name": "chosen_entry",
             "comment": "placed by the test"})
        named_proj.write_text(json.dumps(doc, indent=2), encoding="utf-8")
        run_named()
        back = json.loads(named_proj.read_text(encoding="utf-8"))
        names = [a.get("user_name") for a in back.get("annotations", [])]
        check("an edit made in --project FILE survives the next run",
              "chosen_entry" in names, names[:6])

    # The default is unchanged: with no --project, the sidecar is still written.
    default_dir = Path(tempfile.mkdtemp(prefix="dsm19_default_"))
    default_bin = default_dir / "t.bin"
    default_bin.write_bytes(binary.read_bytes())
    subprocess.run(
        [args.deasmiigs, str(default_bin), "--cpu", "6502", "--format", "binary",
         "--load", hex(LOAD), "--entry", hex(LOAD), "--clean",
         "-o", str(default_dir / "t.s")],
        capture_output=True, text=True, cwd=default_dir)
    check("without --project the <input>.dproj sidecar is still written",
          (default_dir / "t.bin.dproj").exists())

    print()
    if failures:
        print("FAIL: deasmiigs_dproj_roundtrip - %d assertion(s): %s"
              % (len(failures), failures))
        return 1
    print("PASS: deasmiigs_dproj_roundtrip - lossless and valid JSON")
    return 0


if __name__ == "__main__":
    sys.exit(main())
