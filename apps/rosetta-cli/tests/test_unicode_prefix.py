#!/usr/bin/env python3
"""Non-ASCII install prefix must not break `rosetta new` template discovery.

Under Windows ACP 1252, a package installed at e.g. Relocate_テスト used to make
`rosetta new` report "no such template" because GetModuleFileNameA /
GetFileAttributesA / getenv could not round-trip the path. Spaces-only prefixes
already worked. This stages a minimal install layout under a Unicode directory
and requires exe-relative discovery without ROSETTA_HOME.
"""
from __future__ import annotations

import argparse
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
    ap.add_argument("--rosetta", required=True)
    ap.add_argument("--source-root", required=True)
    args = ap.parse_args()
    rosetta_src = Path(args.rosetta)
    source_root = Path(args.source_root)
    if not rosetta_src.exists():
        print("SKIP: rosetta not present")
        return 0
    templates = source_root / "templates"
    if not (templates / "sys16").is_dir():
        print("SKIP: templates/sys16 missing")
        return 0

    tmp = Path(tempfile.mkdtemp(prefix="cli_u8_"))
    # Katakana "test" — outside CP1252.
    prefix = tmp / "Relocate_テスト" / "pkg"
    bin_dir = prefix / "bin"
    share = prefix / "share" / "rosetta"
    work = tmp / "Relocate_テスト" / "work"
    bin_dir.mkdir(parents=True)
    share.mkdir(parents=True)
    work.mkdir(parents=True)
    shutil.copy2(rosetta_src, bin_dir / rosetta_src.name)
    shutil.copytree(templates, share / "templates")

    env = {k: v for k, v in os.environ.items() if k.upper() not in {
        "ROSETTA_HOME", "ROSETTA_ROOT"}}
    env["PATH"] = str(bin_dir) + os.pathsep + env.get("PATH", "")

    print("Unicode prefix: exe-relative template discovery")
    rosetta = bin_dir / rosetta_src.name
    r = subprocess.run([str(rosetta), "new", "sys16", "proj_u8"],
                       cwd=str(work), env=env, capture_output=True, text=True)
    out = (r.stdout + r.stderr).strip()
    check("`rosetta new sys16` exits 0 under Unicode prefix", r.returncode == 0, out[:120])
    main_s = work / "proj_u8" / "main.s"
    check("  ...and scaffolds main.s", main_s.is_file(),
          sorted(p.name for p in (work / "proj_u8").iterdir()) if (work / "proj_u8").is_dir() else "missing")

    print("\nUnicode prefix: ROSETTA_HOME with non-ASCII path")
    env2 = dict(env)
    env2["ROSETTA_HOME"] = str(share)
    r2 = subprocess.run([str(rosetta), "new", "nda", "proj_home"],
                        cwd=str(work), env=env2, capture_output=True, text=True)
    check("`new` with Unicode ROSETTA_HOME exits 0", r2.returncode == 0,
          (r2.stdout + r2.stderr).strip()[:120])
    check("  ...and scaffolds nda main.s", (work / "proj_home" / "main.s").is_file())

    print()
    # Best-effort cleanup; keep on failure for inspection.
    if not failures:
        shutil.rmtree(tmp, ignore_errors=True)
        print("PASS: unicode_prefix - template discovery works under non-ASCII install prefix")
        return 0
    print(f"FAIL: unicode_prefix - {len(failures)} assertion(s): {failures}")
    print(f"  kept tree: {tmp}")
    return 1


if __name__ == "__main__":
    sys.exit(main())