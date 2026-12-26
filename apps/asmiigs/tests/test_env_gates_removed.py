#!/usr/bin/env python3
"""Removed environment switches stay removed.  Ledger ASM-184, ASM-185..189, L65-18.

docs/internal/ENV_GATE_AUDIT_2026-11-16.md measured every byte-affecting
environment gate of asmiigs against the three GS/OS corpus scopes.  For 26 of
them the default was right and `=0` brought back an earlier, wrong output
(1 to 36 modules moved; some sources stopped assembling).  ASM-184 removed the
reads and the off paths, so the corrected behaviour is the only one.

Class B (default OFF; `=1` changed bytes) removals follow the same check:
ROSETTA_SYMDIFF_RELOC (ASM-185, 29 modules moved at =1),
ROSETTA_EXPORT_RECORD_MEMBERS (ASM-186, 36), ROSETTA_SUPER_INTERSEG (ASM-187,
now the CLI option --super-interseg only, 31), ROSETTA_OMF_LEGACY_EXPR_POS and
ROSETTA_OMF_LEGACY_SYM (L65-18, 36 each), ROSETTA_NO_MACRO_OVERRIDE (ASM-188:
whether a macro replaces a directive follows the file's dialect; 36 moved, 13
failed at =1), ROSETTA_MPW_RECORDS (ASM-189: an operandless RECORD is always MPW
storage; the =0 template reading and the =1 field-equate path are gone).

Class C (no corpus effect either way; ASM-190): ASM_EXPR_STRICT,
ROSETTA_ASSUME_TRACKING, ROSETTA_EXPRESS_BYTE_EXACT, ROSETTA_EXPRESS_RELOCS,
ROSETTA_HONOR_ORG, ROSETTA_MACRO_S2I, ROSETTA_ENDF_NOBYTE,
ROSETTA_ATLOCAL_RELOC, ROSETTA_DOTTED_RELOC_ORG, ROSETTA_RELOC_SHIFT8,
ROSETTA_RELOC_ORG_OFFSET, ROSETTA_EXTERN_RELOC_FIX, ROSETTA_SCOPE2,
ROSETTA_SCOPE2_TRAMPOLINE, and ROSETTA_RELOC_AUDIT (whose only reports came
from the removed paths).  No corpus scope moved for them before removal, so
the corpus check cannot tell the old binary from the new one; the second check
does: the asmiigs binary must not carry any of these names, which every
getenv() read and registry row did.

ASM-192 (class C, reached, decided by citation): ROSETTA_CHAR_ESCAPES,
ROSETTA_EQU_REDEF, ROSETTA_UNDERSCORE_ENDS_SCOPE, ROSETTA_RECORD_LABEL_SETTLE.
Each one's cited rule is now the only behaviour; test_fail_loud.py checks the
bytes.

Check: each corpus scope, assembled with every removed variable set to "0" and
then to "1", still equals its blessed baseline (gsos_corpus.py exits 1 on any
moved hash).  Before the removal, "0" moved modules for every class A
variable and "1" for every class B one.
Exit 77 when the corpus is absent, as the corpus gates do.

ROS-3 (2026-12-16): one run of all three scopes twice took longer than the
1800 s ctest budget (each scope is about 5 minutes on the NAS corpus, so six
runs plus contention).  --scope selects one piece: "names" is the binary check
alone and needs no corpus, so it runs everywhere; "toolbox_asm", "toolbox_a"
and "masters" are one corpus scope each at =0 and =1.  CMakeLists.txt
registers one test per piece.  "all" (the default) keeps the old single run.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

REMOVED = (
    "ASM_BRANCH_NARROW", "ASM_LAYOUT_SETTLE", "ASM_RELAX_LOCALS",
    "ROSETTA_BRANCH_SHRINK_FWD", "ROSETTA_DCB_LONGEXPR", "ROSETTA_DCW_LABEL_RELOC",
    "ROSETTA_DL_RELOC_EXPR", "ROSETTA_ENTRY_PROC_ALIAS", "ROSETTA_EQU_PROC_ALIAS",
    "ROSETTA_EXTERN_ADDEND", "ROSETTA_LOCAL_PROC_SCOPE", "ROSETTA_LONGA_WINS",
    "ROSETTA_MACRO_LAB_DEFER", "ROSETTA_MACRO_REENTRANT", "ROSETTA_NOT_C5",
    "ROSETTA_ORG_SKIP_GUARD", "ROSETTA_PLAIN_PROC_ALIAS", "ROSETTA_PROC_LOCAL_REF",
    "ROSETTA_RECORD_EQU_QUALIFY", "ROSETTA_RECORD_SEGMENTS", "ROSETTA_SEG_RESUME",
    "ROSETTA_STRING_PASCAL_DC", "ROSETTA_TEMPORG_REVERT", "ROSETTA_WIDE_RELOC",
    "ROSETTA_WORD_OPS", "ROSETTA_WORD_OP_MOD",
    # class B
    "ROSETTA_SYMDIFF_RELOC", "ROSETTA_EXPORT_RECORD_MEMBERS", "ROSETTA_SUPER_INTERSEG",
    "ROSETTA_OMF_LEGACY_EXPR_POS", "ROSETTA_OMF_LEGACY_SYM", "ROSETTA_NO_MACRO_OVERRIDE",
    "ROSETTA_MPW_RECORDS",
)

# Class C (ASM-190): no reader is left, so the name is absent from the binary.
NOT_IN_BINARY = (
    "ASM_EXPR_STRICT", "ROSETTA_ASSUME_TRACKING", "ROSETTA_EXPRESS_BYTE_EXACT",
    "ROSETTA_EXPRESS_RELOCS", "ROSETTA_HONOR_ORG", "ROSETTA_MACRO_S2I",
    "ROSETTA_ENDF_NOBYTE", "ROSETTA_ATLOCAL_RELOC", "ROSETTA_DOTTED_RELOC_ORG",
    "ROSETTA_RELOC_SHIFT8", "ROSETTA_RELOC_ORG_OFFSET", "ROSETTA_EXTERN_RELOC_FIX",
    "ROSETTA_SCOPE2", "ROSETTA_SCOPE2_TRAMPOLINE", "ROSETTA_RELOC_AUDIT",
    "ASM_BRANCH_NARROW",
    # ASM-192
    "ROSETTA_CHAR_ESCAPES", "ROSETTA_EQU_REDEF", "ROSETTA_UNDERSCORE_ENDS_SCOPE",
    # ASM-193
    "ROSETTA_CHECKSIZE_FATAL",
    # ASM-194 (lib65816, linked into asmiigs)
    "ASM_WARN_MULTIDEF",
    # LNK-67 (asmiigs registry and lib65816 reader)
    "ROSETTA_EVAL_EXPR",
    # ASM-197 (now --no-fail-on-codegen-error)
    "ASM_FAIL_ON_CODEGEN_ERROR",
    "ROSETTA_RECORD_LABEL_SETTLE",
)

HERE = Path(__file__).resolve().parent
BASE = HERE / "baselines"
# The same arguments as the asmiigs_corpus* registrations in CMakeLists.txt.
SCOPES = {
    "toolbox_asm": (["--min-selected", "120", "--max-failures", "0", "--suffixes", ".asm",
                      "--baseline", str(BASE / "gsos_corpus_toolbox.json")], {}),
    "toolbox_a": (["--suffixes", ".a,.aii", "--min-selected", "100", "--max-failures", "5",
                         "--baseline", str(BASE / "gsos_corpus_toolbox_a.json")], {}),
    "masters": (["--min-selected", "90", "--max-failures", "0",
                       "--baseline", str(BASE / "gsos_corpus_masters.json")],
                      {"GSOS_CORPUS_SCOPE": "gsos"}),
}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--scope", default="all", choices=("all", "names", *SCOPES),
                    help="names = the binary check only; a scope name = that "
                         "corpus scope at =0 and =1; all = every piece")
    a = ap.parse_args()
    want_names = a.scope in ("all", "names")
    scopes = {k: v for k, v in SCOPES.items() if a.scope in ("all", k)}
    clean = {k: v for k, v in os.environ.items() if k not in REMOVED}
    fails, skipped, ran = [], 0, 0
    blob = Path(a.asmiigs).read_bytes()
    carried = [n for n in NOT_IN_BINARY if n.encode() + b"\0" in blob]
    if not want_names:
        pass
    elif carried:
        print("  FAIL  asmiigs still carries removed names: %s" % ", ".join(carried))
        fails.append("binary names")
    else:
        print("  PASS  asmiigs carries none of the %d class C names" % len(NOT_IN_BINARY))
    for value in ("0", "1"):
        for name, (args, extra) in scopes.items():
            env = dict(clean, ASMIIGS=a.asmiigs, **extra)
            env.update({k: value for k in REMOVED + NOT_IN_BINARY})
            r = subprocess.run([sys.executable, str(HERE / "gsos_corpus.py"), *args],
                               capture_output=True, text=True, errors="replace", env=env,
                               timeout=900)
            if r.returncode == 77:
                skipped += 1
                print("  SKIP  %s (corpus absent)" % name)
                continue
            ran += 1
            ok = r.returncode == 0
            print("  %s  %s with all removed switches =%s" % ("PASS" if ok else "FAIL", name, value))
            if not ok:
                fails.append("%s =%s" % (name, value))
                print((r.stdout + r.stderr)[-1500:])
    if not ran and not fails and scopes:
        if want_names:
            print("PASS: %d class C names gone; SKIP corpus scopes (corpus absent)"
                  % len(NOT_IN_BINARY))
            return 0
        print("SKIP: no corpus scope available")
        return 77
    if fails:
        print("FAIL: a removed switch still changes output: %s" % fails)
        return 1
    if not scopes:
        print("PASS: %d class C names gone" % len(NOT_IN_BINARY))
        return 0
    print("PASS: the %d removed switches change nothing (%d scope runs)%s"
          % (len(REMOVED), ran,
             "; %d class C names gone" % len(NOT_IN_BINARY) if want_names else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
