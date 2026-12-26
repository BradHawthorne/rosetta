#!/usr/bin/env python3
"""A green `ctest` must say what it did NOT cover.  Ledger TST-14.

CI runs plain `ctest` and reports a green check. That check is weaker than it
looks and nothing in the tree said so:

  * **Five gates need licensed source trees** this repository cannot ship
    (`GSOS_SRC`, `ORCA_AINCLUDE`) and a sixth needs a firmware tree
    (`FIRMWARE_SRC_ROOT`). Without them each exits 77 and CTest records
    `Skipped` -- which does not fail the run and is invisible in the summary
    line. Those six are not incidental: they are the assembler's only external
    oracle and **every round-trip quality number** the project quotes.
  * A test can also stop registering entirely -- eleven sit inside
    `if(EXISTS ...)` wrappers, and the count moves with the Python version found
    at configure time. A gate that vanishes looks exactly like a gate that never
    existed.

So a run can lose coverage in two directions and still print `100% tests
passed`. This turns that into an explicit, checkable claim:

  * every skip must be one we DECLARED, with a named reason;
  * an undeclared skip fails the run -- that is a gate degrading quietly;
  * the registered count must meet a floor -- that is a gate disappearing;
  * and the report always NAMES what did not run, so a green check is read for
    what it is.

Run it on a `ctest` log:

    ctest --output-on-failure > ctest.log 2>&1 || true
    python scripts/check_ctest_coverage.py --log ctest.log --min-registered 270
"""
from __future__ import annotations

import argparse
import os
import re
import sys

# Gates that legitimately skip, and what each one needs. The point of naming
# them is that a skip NOT on this list is a defect, not a fact of life.
DECLARED_SKIPS = {
    "asmiigs_gsos_corpus":
        ("GSOS_SRC + ORCA_AINCLUDE",
         "the assembler's only external oracle: 127 modules of untouched Apple "
         "source, compared against blessed output hashes"),
    "asmiigs_gsos_corpus_masters":
        ("GSOS_SRC + ORCA_AINCLUDE",
         "96 GS.OS masters, same comparison"),
    "deasmiigs_corpus_roundtrip":
        ("GSOS_SRC + ORCA_AINCLUDE",
         "decompile -> reassemble code identity over the corpus"),
    "deasmiigs_linked_roundtrip":
        ("GSOS_SRC + ORCA_AINCLUDE",
         "round trip measured on the LINKED image -- the arbiter for DSM-33"),
    "deasmiigs_reloc_fidelity":
        ("GSOS_SRC + ORCA_AINCLUDE",
         "relocation sites kept / lost / invented across the corpus"),
    # Ledger ORCA-02.  These need the Apple corpus but NOT ORCA: they assemble
    # it against `stdlib/orca-compat/` and require byte-identity with the
    # ORCA-built baselines.  They are the only registered proof that the
    # compatibility layer works at all, so a checkout WITH the corpus and
    # WITHOUT ORCA -- the documented common case -- now gets real coverage
    # where it previously got none.
    "asmiigs_corpus_orca_absent":
        ("GSOS_SRC",
         "117 toolbox modules assembled against stdlib/orca-compat/, compared "
         "byte-for-byte against the ORCA-built baseline"),
    "asmiigs_corpus_masters_orca_absent":
        ("GSOS_SRC",
         "69 GS.OS masters, same comparison, ORCA absent"),
    # Ledger GSOS61-45.  .a/.aii is a separate ratchet from the .asm gate.
    "asmiigs_gsos_corpus_a":
        ("GSOS_SRC + ORCA_AINCLUDE",
         "self-contained toolbox .a/.aii modules, compared against their own "
         "blessed output hashes"),
    "asmiigs_corpus_external_oracle":
        ("ROSETTA_GSOS_REFERENCE",
         "assembled objects compared with reference files by differing-byte "
         "count and offset; Resource.a is reported as RESOURCE.MGR"),
    # Ledger GSOS61-48.  The controls run; the Apple census does not.
    # (gsos61_cpascal_excluded was retired by GSOS61-106: the owner chose cciigs/pciigs.)
    "gsos601_census_ratchet":
        ("GSOS_SRC + ROSETTA_GSOS_REFERENCE + ROSETTA_GSOS_CENSUS_BUDGET",
         "synthetic differing-byte and re-bless controls, then a skip until "
         "a re-measured budget exists.  Historical byte budgets are not copied."),
    "byte_diff_ad35driver":
        ("FIRMWARE_SRC_ROOT, or the private oracle checkout (ROSETTA_ORACLE_DIR)",
         "byte comparison against a golden this toolchain produced"),
    # Clean-slate public tree: the Apple reference files under
    # validation/references/ are kept in a private oracle checkout.  These
    # three gates stay registered and scripts/oracle_gate.py exits 77 when
    # neither that checkout (ROSETTA_ORACLE_DIR) nor validation/references/
    # is present.  With the references present they run and must pass.
    "linkiigs_regression_minimal":
        ("the private oracle checkout (ROSETTA_ORACLE_DIR)",
         "linked-OMF bytes of the minimal linker fixture compared with the "
         "captured reference"),
    "byte_diff_atalk_port7":
        ("the private oracle checkout (ROSETTA_ORACLE_DIR)",
         "loaded-memory image identity of Port7 against the Apple-built "
         "reference"),
    "byte_diff_serial":
        ("the private oracle checkout (ROSETTA_ORACLE_DIR)",
         "SERIAL driver image compared with Apple's shipped serial.bin slice, "
         "within the MAX_DIFFS ratchet"),
    "gssquared_coverage_mapping":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED)",
         "actual independently relocated CPU execution, bound coverage and overlay controls"),
    "ctrl_session":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED) and boot image (ROSETTA_BOOT_IMAGE)",
         "guest RAM write/read/assert negative controls and retained CTRL failure diagnostics"),
    # Ledger LOOPA-09.  These used to exit 0 with no SKIP_RETURN_CODE when the
    # emulator was absent, so CTest scored a missing oracle as "Passed" and
    # this gate could not see it.  Absence is now a declared skip; a present
    # emulator that does not run the binary is a failure.
    "rt_fixed_fmul_value":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED)",
         "the fixed-point ~FMUL value on the emulator, bound to the run's own "
         "spike_e1.bin and PINS identity"),
    "rt_fixed_fmul_value_real_controls":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED)",
         "BRK / wild-jump / refused-injection fixtures must fail the value gate"),
    # Ledger LOOPA-12 (audit A38).
    "crt0_exit_verdict":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED) and boot image (ROSETTA_BOOT_IMAGE)",
         "a crt0 C program that returns from main is exited with correct values; "
         "its BRK variant stays crashed and its spin variant is not exited"),
    # Audit A36: exits 77 on any host without a fork build, and was not
    # declared, so the coverage gate went red on every emulator-less host.
    "lib65816_cpu_differential":
        ("GSSquared-fork source + build/lib archives (ROSETTA_GSSQUARED / "
         "ROSETTA_GSSQUARED_BUILD) and gcc/g++ on PATH",
         "lib65816 vs GSSquared CPU over 103 vectors; any divergence outside the "
         "3 allowlisted COP/BRK stop-policy rows fails (LOOP-04)"),
    "differential_harness":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED) and boot image (ROSETTA_BOOT_IMAGE)",
         "non-skipped behavioral boot proof; an infrastructure self-comparison does not establish guest behavior"),
    # Ledger LOOPA-01.
    "gsos_float_gssquared":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED) and a GS/OS Finder disk (ROSETTA_GSOS_FINDER_IMAGE)",
         "C float values computed by the real SANE in a program GS/OS launched, with a negative control"),
    # Ledger LOOPX-06.  The harnesses are registered.  Absence of the
    # emulator or the Finder disk is a declared skip, not a pass.
    "loop01_gsos":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED) and a GS/OS Finder disk (ROSETTA_GSOS_FINDER_IMAGE)",
         "a Rosetta S16 booted by GS/OS, with the Banner[0] mutation reporting actual $F0 and $70"),
    "sim10_rom_sane":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED) and a GS/OS Finder disk (ROSETTA_GSOS_FINDER_IMAGE)",
         "Apple ROM SANE, 35 of 35 peek clauses, and a NanDiv payload negative control"),
    "gsos_value_batch":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED) and a GS/OS Finder disk (ROSETTA_GSOS_FINDER_IMAGE)",
         "C float cases in one GS/OS S16, judged from the WDM transcript, with a patched ~FADD"),
    "gsos_pascal_batch":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED) and a GS/OS Finder disk (ROSETTA_GSOS_FINDER_IMAGE)",
         "Pascal real cases in one GS/OS S16, judged from the WDM transcript, with a patched ~FADD"),
    # Ledger LOOPA-12 (audit A40, A48).
    "driver_live_vocabulary":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED) and a GS/OS Finder disk (ROSETTA_GSOS_FINDER_IMAGE)",
         "run_to_prompt with a value obligation (pass and fail) and the fork's real CRASH_BRK, GSOS_ERROR and 5-frame verdicts"),
    # CI run 49682970737 (2026-12-15): six more gates skipped on every hosted
    # runner and were not declared.  Each skips only when an input this
    # repository cannot ship is absent, and each says so on stdout.
    "asmiigs_env_gates_removed_toolbox_asm":
        ("GSOS_SRC (external/GSOS_6.0.1_source, git-ignored Apple source)",
         "the removed ROSETTA_* environment gates leave the toolbox .asm corpus scope at its "
         "blessed hashes (the binary-name check is asmiigs_env_gates_removed_names, "
         "which always runs)"),
    "asmiigs_env_gates_removed_toolbox_a":
        ("GSOS_SRC (external/GSOS_6.0.1_source, git-ignored Apple source)",
         "the removed ROSETTA_* environment gates leave the toolbox .a/.aii corpus scope at its "
         "blessed hashes (the binary-name check is asmiigs_env_gates_removed_names, "
         "which always runs)"),
    "asmiigs_env_gates_removed_masters":
        ("GSOS_SRC (external/GSOS_6.0.1_source, git-ignored Apple source)",
         "the removed ROSETTA_* environment gates leave the GS/OS masters corpus scope at its "
         "blessed hashes (the binary-name check is asmiigs_env_gates_removed_names, "
         "which always runs)"),
    "asmiigs_gsos_common_equ_listing":
        ("GSOS_SRC (GS.OS/Common/common.equ.src and Apple's listing)",
         "common.equ assembled and compared with Apple's own listing"),
    "linkiigs_lib_private_relexpr":
        ("GSOS_SRC (A.U.G/Installer/Objects/GSOString.lib)",
         "private symbols and relocation expressions pulled from Apple's library"),
    "cciigs_shape_gsos":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED) and a GS/OS Finder disk (ROSETTA_GSOS_FINDER_IMAGE)",
         "cciigs code-shape programs booted by GS/OS on the emulator"),
    "lineprofile_dual":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED / GSSquared.exe)",
         "line profile from sim_runner compared with the GSSquared fork's profile"),
    "value_harness_dual":
        ("a runnable GSSquared-fork (ROSETTA_EMULATOR_GSSQUARED / GSSquared.exe)",
         "value-harness results compared between sim_runner and the GSSquared fork"),
}

SUMMARY = re.compile(r"(\d+)% tests passed(?:,\s*(\d+) tests failed)? out of\s*(\d+)")
SKIPPED = re.compile(r"Test\s+#\d+:\s+(\S+)\s+\.*\**Skipped")
RAN = re.compile(r"Test\s+#\d+:\s+(\S+)\s")
FAILED = re.compile(
    r"Test\s+#\d+:\s+(\S+)\s+\.*\**(?:Failed|Timeout|Exception|Not Run)")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--log", required=True, help="a ctest --output-on-failure log")
    ap.add_argument("--min-registered", type=int, default=0,
                    help="fail if fewer tests registered than this (a gate that "
                         "stops registering is invisible otherwise)")
    ap.add_argument("--oracle-tests", metavar="FILE",
                    help="oracle_machine_tests.txt from a -DROSETTA_ORACLE_MACHINE=ON "
                         "build: every test named there must appear in the log and "
                         "must not be Skipped, declared or not (ledger LOOPX-01)")
    args = ap.parse_args()

    try:
        text = open(args.log, encoding="utf-8", errors="replace").read()
    except OSError as exc:
        print("FAIL: cannot read %s (%s)" % (args.log, exc))
        return 1

    summaries = list(SUMMARY.finditer(text))
    if not summaries:
        print("FAIL: no ctest summary line in %s -- the run did not finish, and "
              "an unfinished run is not a pass" % args.log)
        return 1
    # A failing test may itself invoke CTest. --output-on-failure includes
    # that child's summary before the enclosing run's verdict. The final
    # summary describes the run we are gating, not the first nested suite.
    m = summaries[-1]
    failed = int(m.group(2) or 0)
    total = int(m.group(3))
    skipped = sorted(set(SKIPPED.findall(text)))
    hard_failed = sorted(set(FAILED.findall(text)))

    problems = []
    if total == 0:
        problems.append("no tests registered -- an empty suite is not a pass")
    if failed or hard_failed:
        problems.append("%d test(s) failed: %s" % (failed, ", ".join(hard_failed)))
    if args.min_registered and total < args.min_registered:
        problems.append(
            "only %d tests registered, floor is %d -- a gate stopped registering, "
            "which looks identical to one that never existed"
            % (total, args.min_registered))

    if args.oracle_tests:
        try:
            oracle = sorted({ln.strip() for ln in open(args.oracle_tests, encoding="utf-8")
                             if ln.strip()})
        except OSError as exc:
            oracle = None
            problems.append("cannot read --oracle-tests %s (%s)" % (args.oracle_tests, exc))
        if oracle is not None and not oracle:
            problems.append("--oracle-tests %s names no test: an ORACLE_MACHINE build "
                            "with no gssquared test proves nothing" % args.oracle_tests)
        ran = set(RAN.findall(text))
        for name in oracle or ():
            if name in skipped:
                problems.append("oracle test %s was Skipped on an ORACLE_MACHINE run -- "
                                "the oracle this machine declares it has did not run" % name)
            elif name not in ran:
                problems.append("oracle test %s does not appear in the log -- it did not run"
                                % name)

    undeclared = [s for s in skipped if s not in DECLARED_SKIPS]
    if undeclared:
        problems.append(
            "undeclared skip(s): %s. A skip is a gate that did not run; if this "
            "one is legitimate, add it to DECLARED_SKIPS with its reason so the "
            "next reader knows what the green check does not cover."
            % ", ".join(undeclared))

    print("ctest coverage report")
    print("  registered : %d" % total)
    print("  failed     : %d" % failed)
    print("  skipped    : %d" % len(skipped))
    if skipped:
        print()
        print("  DID NOT RUN -- these defect classes are unguarded in this run:")
        for s in skipped:
            need, why = DECLARED_SKIPS.get(s, ("?", "undeclared"))
            print("    %-32s needs %s" % (s, need))
            print("        %s" % why)
        missing = sorted({DECLARED_SKIPS[s][0] for s in skipped
                          if s in DECLARED_SKIPS})
        print()
        print("  Set %s to close this gap." % " and ".join(missing))
        if any("GSOS_SRC" in m for m in missing):
            print()
            print("  The GS/OS corpus is Apple's and is deliberately not")
            print("  redistributed here.  Fetch it and unpack so that")
            print("  external/GSOS_6.0.1_source/GSToolbox exists:")
            print("      https://archive.org/details/GSOS_6.0.1_source")
            print("  `external/` is git-ignored.  See scripts/corpus_location.py.")
        if any("ORCA" in m for m in missing):
            print()
            print("  ORCA is optional -- stdlib/orca-compat/ covers 181 of 223")
            print("  modules byte-identically.  For the rest, ByteWorks publish it:")
            print("      https://github.com/orgs/byteworksinc/repositories")
    else:
        print()
        print("  Every registered gate ran.")

    if problems:
        print()
        for p in problems:
            print("FAIL: " + p)
        return 1

    print()
    print("PASS: %d registered, 0 failed, %d skipped and every skip declared"
          % (total, len(skipped)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
