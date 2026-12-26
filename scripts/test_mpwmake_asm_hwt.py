#!/usr/bin/env python3
"""MPW AsmIIGS `-h` and `-wt` are accepted and change no output byte.  GSOS61-67.

GSFirmware's makefiles assemble with `AsmIIgs {userAOptions} -h X.aii -wt -o X.obj`
(Applesoft, Monitor, Serial, SmartPort, ATALK, AD3.5Driver).  mpwmake refused both
options (GSOS61-62: an untranslated MPW option must not pass through, since asmiigs
reads `-h` as --help).  No AsmIIGS option reference is on disk, so the meaning is
measured, not assumed: with both dropped, Apple's Applesoft.make built by mpwmake
gives Applesoft.rel, Applesoft and ::bin:Applesoft.bin byte-identical to Apple's.
`-sym` is not measured and stays refused (`-unsafe`, `-wi`, `-w`: GSOS61-71; `-t`: GSOS61-84;
`-f`: GSOS61-92).

Checks:
  - a makefile line `AsmIIgs -h a.aii -wt -o a.obj` builds, and the object equals
    plain `asmiigs a.aii -o` output;
  - `-sym` is still refused;
  - (GS/OS tree present) Applesoft.make via mpwmake gives Applesoft.rel, Applesoft and
    ::bin:Applesoft.bin byte-identical to Apple's.
"""
from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parent))
import corpus_location  # noqa: E402

SRC = "         MACHINE 65816\nmain     PROC\n         LDA #1\n         RTL\n         ENDP\n         END\n"
failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def mpwmake(a, makefile: Path, target: str, root: Path) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", str(makefile),
                           "--target", target, "--root", str(root),
                           "--asmiigs", str(a.asmiigs.resolve()),
                           "--linkiigs", str(a.linkiigs.resolve()),
                           "--makebin", str(a.makebin.resolve())],
                          cwd=root, capture_output=True, text=True, timeout=600)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    ap.add_argument("--makebin", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-hwt-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(
            "a.obj ƒ a.aii\n    AsmIIgs -h a.aii -wt -o a.obj\n"
            "u.obj ƒ a.aii\n    AsmIIgs a.aii -sym on -o u.obj\n", encoding="utf-8", newline="\n")
        r = mpwmake(a, cwd / "Makefile", "a.obj", cwd)
        ok = r.returncode == 0 and (cwd / "a.obj").is_file()
        check("AsmIIgs -h a.aii -wt -o a.obj builds", ok, (r.stderr + r.stdout).strip()[-200:])
        subprocess.run([str(a.asmiigs.resolve()), "a.aii", "-o", "p.obj"], cwd=cwd,
                       capture_output=True, text=True, timeout=60)
        check("  ...the object equals plain asmiigs output",
              ok and (cwd / "a.obj").read_bytes() == (cwd / "p.obj").read_bytes())
        r = mpwmake(a, cwd / "Makefile", "u.obj", cwd)
        check("-sym is still refused (not measured)",
              r.returncode != 0 and "-sym" in (r.stderr + r.stdout), (r.stderr + r.stdout).strip()[-200:])

        root = corpus_location.find_corpus()
        fw = Path(root) / "GSFirmware" if root else None
        if not (fw and (fw / "Applesoft" / "Applesoft.make").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            w = cwd / "fw" / "GSFirmware"
            (w / "Applesoft").mkdir(parents=True)
            (w / "bin").mkdir()
            for f in fw.glob("*.aii"):
                shutil.copy2(f, w / f.name)
            for n in ("APPLESOFT.aii", "Applesoft.make"):
                shutil.copy2(fw / "Applesoft" / n, w / "Applesoft" / n)
            d = w / "Applesoft"
            r = mpwmake(a, d / "Applesoft.make", "Applesoft", d)
            check("Apple's Applesoft.make runs", r.returncode == 0, (r.stderr + r.stdout).strip()[-200:])
            for ours, apple in ((d / "Applesoft.rel", fw / "Applesoft" / "Applesoft.rel"),
                                (d / "Applesoft", fw / "Applesoft" / "Applesoft"),
                                (w / "bin" / "Applesoft.bin", fw / "Applesoft" / "Applesoft")):
                got = ours.read_bytes() if ours.is_file() else b""
                check(f"  {ours.relative_to(w)} is byte-identical to Apple's {apple.name}",
                      got == apple.read_bytes(), f"{len(got)} vs {apple.stat().st_size} bytes")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
