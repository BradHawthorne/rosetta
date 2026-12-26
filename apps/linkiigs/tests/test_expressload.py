#!/usr/bin/env python3
"""ExpressLoad output must be a file linkiigs itself accepts.  Ledger LNK-06.

Three independent problems, and a fourth in the flag that selects it:

  * The 12-byte name region was written as ten name bytes plus two zeroes with
    `DISPDATA` hard-coded to 56.  The OMF name region is LOADNAME (10) followed
    by SEGNAME as a **Pascal string**, so the length byte landed at +54 and was
    0: `dumpiigs` showed `name=""`, the body actually began at 55, and
    `linkiigs --verify` rejected its own output.  Every size in the writer used
    the same constant, so `BYTECNT` was wrong too and a segment walk desynced at
    the first boundary.
  * Relocations used to be refused-loud (after silent-drop era); now RelocDict
    emits cRELOC/cINTERSEG after LCONST for ExpressLoad Process_Reloc.
  * `--format tool` encodes tool# as ProDOS filetype $B8 + auxtype in a .meta`r
    sidecar; `-T 5` / `-T 200` OMF may match but meta must differ.
  * `-E` was a complete no-op; a link with and without it was byte-identical,
    while `--help` advertised "Generate ExpressLoad header".

The verify assertion is the load-bearing one: "linkiigs writes a file that
linkiigs rejects" is the whole finding, and only running `--verify` on the
output can see it.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

PLAIN = ("        LONGA ON\n"
         "NSEG    START\n"
         "        LDA #$01\n"
         "        RTL\n"
         "        END\n")

WITH_RELOC = ("        LONGA ON\n"
              "ESEG    START\n"
              "efn     LDA #$01\n"
              "        DC.L efn\n"
              "        RTL\n"
              "        END\n")

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("asmiigs", "linkiigs", "dumpiigs"):
        ap.add_argument(f"--{t}", required=True)
    args = ap.parse_args()
    for t in ("asmiigs", "linkiigs", "dumpiigs"):
        if not Path(getattr(args, t)).exists():
            print(f"SKIP: {t} not present")
            return 0

    tmp = Path(tempfile.mkdtemp(prefix="lnk06_"))

    def run(exe, *a):
        return subprocess.run([exe, *a], capture_output=True, text=True, cwd=tmp)

    for name, src in (("plain", PLAIN), ("reloc", WITH_RELOC)):
        (tmp / f"{name}.s").write_text(src)
        r = run(args.asmiigs, f"{name}.s", "-o", f"{name}.omf")
        if r.returncode != 0:
            print(f"FAIL: assembling {name}\n{r.stdout}{r.stderr}")
            return 1

    print("LNK-06: ExpressLoad output passes linkiigs' own --verify")
    r = run(args.linkiigs, "plain.omf", "-o", "el.out", "--format", "expressload")
    check("the link succeeds", r.returncode == 0,
          (r.stdout + r.stderr).strip().splitlines()[-1:] if r.returncode else "")
    v = run(args.linkiigs, "--verify", "el.out")
    check("--verify accepts it", "PASS" in v.stdout and v.returncode == 0,
          (v.stdout + v.stderr).strip().splitlines()[:1])

    print("\nLNK-06: the segments are named and the file walks end to end")
    d = run(args.dumpiigs, "el.out").stdout
    check("the index segment is named", 'name="~ExpressLoad"' in d,
          [l.strip() for l in d.splitlines() if "name=" in l][:2])
    check("the walk is not aborted", "aborted=false" in d,
          [l.strip() for l in d.splitlines() if "aborted" in l][:1])
    check("both segments are present", d.count("segment ") >= 2,
          [l.strip() for l in d.splitlines() if l.strip().startswith("segment")][:3])

    print("\nLNK-06: relocations emit RelocDict (cRELOC), not refuse/drop")
    r = run(args.linkiigs, "reloc.omf", "-o", "rel.out", "--format", "expressload")
    check("a relocation-carrying input links", r.returncode == 0,
          f"rc={r.returncode} {(r.stdout + r.stderr).strip().splitlines()[:2]}")
    check("  ...and writes output", (tmp / "rel.out").exists())
    v = run(args.linkiigs, "--verify", "rel.out")
    check("  ...and --verify PASS", "PASS" in v.stdout and v.returncode == 0,
          (v.stdout + v.stderr).strip().splitlines()[:1])
    d = run(args.dumpiigs, "rel.out").stdout
    # LNK-36: a lone site packs as a one-site SUPER, as MPW LinkIIGS writes it.
    check("  ...and dumpiigs sees the relocation (cRELOC or SUPER)", "cRELOC" in d or "SUPER" in d,
          [l.strip() for l in d.splitlines() if "cRELOC" in l or "reloc" in l.lower()][:3])

    print("\nLNK-06: --format tool writes ExpressLoad + ProDOS meta (tool#)")
    r = run(args.linkiigs, "plain.omf", "-o", "t5.out", "--format", "tool", "-T", "5")
    check("tool -T 5 links", r.returncode == 0, f"rc={r.returncode}")
    check("  ...and writes .meta", (tmp / "t5.out.meta").is_file())
    meta5 = (tmp / "t5.out.meta").read_text(encoding="utf-8", errors="replace")
    # COMP-03 (reopened 2026-09-07): Apple File Type Notes assign $BA to Tool
    # files (aux $0000) and $B8 to NDAs; stock TOOL files are BA/0000.  The
    # earlier $B8/aux=tool# expectation here was the wrong oracle.  The tool
    # number, which Apple carries in the TOOLnnn filename, is kept in the
    # sidecar's own tool_number line.
    check("  ...meta filetype $BA (Tool)", "file_type=0xBA" in meta5, meta5.strip().splitlines())
    check("  ...meta aux_type=0", "aux_type=0x0000" in meta5, meta5.strip().splitlines())
    check("  ...meta tool_number=5", "tool_number=5\n" in meta5, meta5.strip().splitlines())
    r = run(args.linkiigs, "plain.omf", "-o", "t200.out", "--format", "tool", "-T", "200")
    check("tool -T 200 links", r.returncode == 0, f"rc={r.returncode}")
    meta200 = (tmp / "t200.out.meta").read_text(encoding="utf-8", errors="replace")
    check("  ...meta tool_number=200", "tool_number=200\n" in meta200, meta200.strip().splitlines())
    check("  ...OMF payloads may match; meta must differ",
          meta5 != meta200)
    v = run(args.linkiigs, "--verify", "t5.out")
    check("  ...and --verify PASS",
          v.returncode == 0 and "OMFCHECK PASS" in (v.stdout + v.stderr),
          (v.stdout + v.stderr).strip().splitlines()[:1])

    print("\nLNK-06: -E is no longer a no-op")
    r = run(args.linkiigs, "plain.omf", "-o", "eflag.out", "-E")
    check("`-E` links", r.returncode == 0, f"rc={r.returncode}")
    d = run(args.dumpiigs, "eflag.out").stdout
    check("  ...and produces ExpressLoad output", 'name="~ExpressLoad"' in d,
          [l.strip() for l in d.splitlines() if "name=" in l][:1])

    print()
    if failures:
        print(f"FAIL: expressload - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: expressload - the writer produces a file linkiigs accepts; tool writes meta")
    return 0


if __name__ == "__main__":
    sys.exit(main())
