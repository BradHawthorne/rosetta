#!/usr/bin/env python3
"""The local oracle release gate.  ROS-3 (2026-12-16); docs/RELEASE_3.0.md.

GitHub's runners cannot hold the licensed inputs (Apple's GS/OS 6.0.1 source,
the ORCA libraries, a GSSquared build), so the gates that compare Rosetta with
them only run on the owner's machine.  This script runs them from a Release
build directory and writes a markdown report for the release notes: the
commit, the SHA-256 of every tool binary it tested, and each gate's result.

  GSOS_SRC=... ORCA_AINCLUDE=... python3 scripts/release_gate.py \
      --build-dir build --out release-gate.md [--jobs 4]

Exit 0 only when every REQUIRED gate passed (not skipped).  OPTIONAL gates need
inputs that may be absent (Apple's reference listings and binaries, a GSSquared
build); their results are recorded either way.
"""
from __future__ import annotations

import argparse
import datetime
import hashlib
import os
import re
import subprocess
import sys
from pathlib import Path

REQUIRED = [
    "asmiigs_gsos_corpus", "asmiigs_gsos_corpus_a", "asmiigs_gsos_corpus_masters",
    "asmiigs_corpus_orca_absent",
    "asmiigs_env_gates_removed_toolbox_asm", "asmiigs_env_gates_removed_toolbox_a",
    "asmiigs_env_gates_removed_masters", "asmiigs_env_gates_removed_names",
    "linkiigs_lib_private_relexpr",
    "deasmiigs_linked_roundtrip", "deasmiigs_reloc_fidelity", "deasmiigs_corpus_roundtrip",
    "cciigs_orca_headers", "pciigs_orca_units",
]
OPTIONAL = [
    "asmiigs_corpus_external_oracle",    # ROSETTA_GSOS_REFERENCE (shipped binaries)
    "asmiigs_gsos_common_equ_listing",   # Apple's own common.equ listing
    "cciigs_shape_gsos", "lineprofile_dual", "value_harness_dual",  # GSSquared fork
]
TOOLS = ["asmiigs", "linkiigs", "deasmiigs", "reziigs", "diskiigs", "dumpiigs",
         "cciigs", "pciigs", "lspiigs", "runiigs", "fesextract", "rosetta"]
RESULT = re.compile(r"Test\s+#\d+:\s+(\S+)\s+\.*\s*(\**\s*\w+[\w ]*?)\s+[\d.]+\s+sec")


def sha256(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def find_tool(build: Path, name: str) -> Path | None:
    for cand in (build / "apps" / name, build / "apps" / "rosetta-cli"):
        for sub in ("", "Release"):
            for ext in ("", ".exe"):
                p = cand / sub / (name + ext)
                if p.is_file():
                    return p
    return None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build-dir", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--config", default="Release")
    a = ap.parse_args()
    root = Path(__file__).resolve().parents[1]
    names = REQUIRED + OPTIONAL
    regex = "^(" + "|".join(names) + ")$"
    log = a.out.with_suffix(".ctest.log")
    r = subprocess.run(["ctest", "--test-dir", str(a.build_dir), "-C", a.config,
                        "-j", str(a.jobs), "--output-on-failure", "-R", regex],
                       capture_output=True, text=True, errors="replace")
    log.write_text(r.stdout + r.stderr, encoding="utf-8")
    results = {}
    for m in RESULT.finditer(r.stdout):
        results[m.group(1)] = m.group(2).replace("*", "").strip()
    commit = subprocess.run(["git", "-c", "safe.directory=*", "-C", str(root),
                             "rev-parse", "HEAD"], capture_output=True,
                            text=True).stdout.strip() or "unknown"
    dirty = subprocess.run(["git", "-c", "safe.directory=*", "-C", str(root), "status",
                            "--porcelain", "--untracked-files=no"],
                           capture_output=True, text=True).stdout.strip()
    ver = re.search(r'#define\s+ROSETTA_VERSION_STRING\s+"([^"]+)"',
                    (root / "platform/include/rosetta_version.h").read_text())
    lines = ["# Local oracle release gate",
             "",
             "- Version: %s" % (ver.group(1) if ver else "?"),
             "- Commit: %s%s" % (commit, " (tracked files modified)" if dirty else ""),
             "- Run: %s" % datetime.datetime.now().astimezone().strftime("%Y-%m-%d %H:%M %Z"),
             "- GSOS_SRC set: %s; ORCA_AINCLUDE set: %s; ROSETTA_GSOS_REFERENCE set: %s"
             % tuple("yes" if os.environ.get(k) else "no"
                     for k in ("GSOS_SRC", "ORCA_AINCLUDE", "ROSETTA_GSOS_REFERENCE")),
             "", "## Tool binaries", "", "| tool | sha256 |", "|---|---|"]
    for t in TOOLS:
        p = find_tool(a.build_dir, t)
        lines.append("| %s | %s |" % (t, sha256(p) if p else "not built"))
    lines += ["", "## Gates", "", "| gate | class | result |", "|---|---|---|"]
    bad = []
    for n in names:
        res = results.get(n, "not registered")
        cls = "required" if n in REQUIRED else "optional"
        lines.append("| %s | %s | %s |" % (n, cls, res))
        if cls == "required" and res != "Passed":
            bad.append("%s (%s)" % (n, res))
    lines += ["", "**%s**" % ("PASS: every required gate passed" if not bad
                              else "FAIL: " + ", ".join(bad)), ""]
    a.out.write_text("\n".join(lines), encoding="utf-8")
    print("\n".join(lines))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
