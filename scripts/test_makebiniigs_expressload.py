#!/usr/bin/env python3
"""MakeBinIIGS skips the ~ExpressLoad segment.  Ledger GSOS61-60.

MPW LinkIIGS writes ExpressLoad load files by default.  Apple's own
GSFirmware/Applesoft/Applesoft.rel has two segments, `~ExpressLoad` (KIND
$8001, 79 bytes of index) and `main` (ORG $D000, $2800 bytes), and
Applesoft.make turns it into the 10240-byte `Applesoft` with
`MakeBinIIgs Applesoft.rel -o Applesoft`; both files are in the tree.
makebiniigs wrote segment 1 to the output, so it produced the 79-byte
ExpressLoad index as `Applesoft` and the code as `Applesoft.2`.

Checks:
  - an ExpressLoad link (linkiigs -E) converts to the same output file, and
    the same set of files, as the plain link of the same object;
  - Apple's Applesoft.rel converts to exactly Apple's Applesoft (SKIP when
    the GS/OS tree is absent).
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parent))
import corpus_location  # noqa: E402

SRC = ("        LONGA ON\n"
       "MAIN    START\n"
       "        LDA #$1234\n"
       "        RTL\n"
       "        END\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--makebiniigs", required=True)
    a = ap.parse_args()
    asm, link, mb = (Path(p).resolve() for p in (a.asmiigs, a.linkiigs, a.makebiniigs))

    def run(cmd, cwd):
        return subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True,
                              text=True, timeout=120)

    with tempfile.TemporaryDirectory(prefix="mb_xl_") as t:
        tmp = Path(t)
        (tmp / "m.s").write_text(SRC)
        r = run([asm, "m.s", "-o", "m.obj"], tmp)
        if r.returncode != 0:
            print("FAIL: assembling\n" + r.stdout + r.stderr)
            return 1
        r1 = run([link, "m.obj", "-o", "plain.rel"], tmp)
        r2 = run([link, "-E", "m.obj", "-o", "xl.rel"], tmp)
        check("both links succeed", r1.returncode == 0 and r2.returncode == 0,
              (r1.stderr + r2.stderr).strip()[-160:])
        check("the -E file has a ~ExpressLoad segment (control)",
              b"~ExpressLoad" in (tmp / "xl.rel").read_bytes())
        (tmp / "p").mkdir()
        (tmp / "x").mkdir()
        rp = run([sys.executable, mb, tmp / "plain.rel", "-o", tmp / "p" / "out"], tmp)
        rx = run([sys.executable, mb, tmp / "xl.rel", "-o", tmp / "x" / "out"], tmp)
        pf = sorted(p.name for p in (tmp / "p").iterdir())
        xf = sorted(p.name for p in (tmp / "x").iterdir())
        check("ExpressLoad file writes the same output files as the plain one",
              rp.returncode == 0 and rx.returncode == 0 and pf == xf, f"plain={pf} xl={xf} {rx.stderr.strip()[-120:]}")
        same = all((tmp / "p" / n).read_bytes() == (tmp / "x" / n).read_bytes()
                   for n in pf if (tmp / "x" / n).exists())
        check("...with the same bytes", pf == xf and same)

        print("\nApple's Applesoft.rel")
        root = corpus_location.find_corpus()
        src = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (src and (src / "Applesoft.rel").is_file() and (src / "Applesoft").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            out = tmp / "Applesoft"
            r = run([sys.executable, mb, src / "Applesoft.rel", "-o", out], tmp)
            want = (src / "Applesoft").read_bytes()
            got = out.read_bytes() if out.exists() else b""
            check("MakeBinIIgs Applesoft.rel -o Applesoft equals Apple's file (10240 bytes)",
                  r.returncode == 0 and got == want,
                  f"rc={r.returncode} len {len(got)} {r.stderr.strip()[-120:]}")
            check("no second output file", not (tmp / "Applesoft.2").exists())

    print()
    if failures:
        print(f"FAIL: makebiniigs_expressload - {len(failures)} assertion(s): {failures}")
        return 1
    print("PASS: makebiniigs_expressload")
    return 0


if __name__ == "__main__":
    sys.exit(main())
