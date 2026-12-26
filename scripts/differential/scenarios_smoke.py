"""Smoke-test scenarios for M0.5.

Intentionally minimal — M0.5 scope is infrastructure, not coverage.
The real scenario set grows from:
  - M1 onward (per-module round-trips register scenarios here)
  - Community bug reports (each becomes a permanent regression fixture)

This file demonstrates the shape of scenario registration so future
additions have a template.
"""

from __future__ import annotations

import os
from pathlib import Path

from .scenario import Scenario, CompareMethod, ProofLevel, register


REPO_ROOT = Path(__file__).resolve().parents[2]

# Ledger INT-10.  The behavioural gate needs a bootable image, and neither this
# repository nor the emulator's tracks one (they are large and mostly
# third-party).  So the image is named by an environment variable, with the
# paired emulator's working image as the default when it happens to be present.
# The gate skips cleanly everywhere else; ROSETTA_REQUIRE_GSSQUARED=1 turns that
# skip into a failure on the machine that is supposed to have the oracle.
BOOT_IMAGE_ENV = "ROSETTA_BOOT_IMAGE"


def _default_boot_images():
    """Where a bootable image might be, without configuration.  Ledger INT-09.

    A sibling `gssquared-fork` checkout is the normal layout, so try that
    before the absolute path, which is one machine's and is kept only as a
    last resort.
    """
    parent = REPO_ROOT.parent
    for rel in ("gssquared-fork", "gssquared", "../gssquared-fork"):
        yield (parent / rel / "corpus" / "_finder.po").resolve()   # boot inputs live in corpus/


def _boot_image() -> Path:
    named = os.environ.get(BOOT_IMAGE_ENV)
    if named:
        return Path(named)          # explicit missing input is a failure
    candidates = list(_default_boot_images())
    # Keep the scenario registered even when no candidate exists. Its missing
    # fixture then appears as a counted behavioral skip, not an absent scenario.
    return next((p for p in candidates if p.exists()), candidates[0])


def register_smoke_scenarios() -> None:
    """Register built-in scenarios.  Idempotent — calling twice is safe
    but will cause duplicate registry entries; call once from the
    top-level runner.
    """
    # Placeholder: harness self-test.  Compares a file against itself,
    # which must always pass.  Proves the binary-compare path works and
    # the scenario-registry/runner plumbing is wired.
    register(Scenario(
        name="harness_self_test",
        description="Harness must correctly identify a file as identical to itself",
        method=CompareMethod.BINARY,
        baseline=str(REPO_ROOT / "CMakeLists.txt"),
        candidate=str(REPO_ROOT / "CMakeLists.txt"),
        proof_level=ProofLevel.INFRASTRUCTURE,
    ))

    # ---------------------------------------------------------------------
    # Behavioural gate (ledger INT-10).
    #
    # Until this landed, `GssquaredDriver.run_to_prompt` had ZERO callers: the
    # emulator integration existed, worked, and was exercised by nothing, while
    # the test named `differential_harness` compared CMakeLists.txt with itself.
    # This scenario is what makes the driver a gated path rather than a script.
    #
    # What it proves and what it does not: it proves the loop plumbing end to
    # end -- detect, launch, boot, parse a verdict, and reject a run that did
    # not actually progress -- against a pinned frame count and a pinned
    # failing-toolbox-return budget.  It does NOT yet prove that Rosetta built
    # the thing being booted; that is the next step, and needs a bootable image
    # this toolchain produces.
    #
    # The numbers are measured, not guessed:
    #   600 frames  -> shr_hash 2E304BF0147B220A, distinct=32, 39710 SHR writes,
    #                  1269 toolbox returns of which 84 return carry=1.
    # The 84 are legitimate startup probes (tool-not-found, already-started, the
    # Loader's NewHandle out-of-memory retries), so the budget is a baseline, not
    # zero.  Re-measured 2026-09-16: the count was 62/1236 until gssquared-fork
    # e68c82e5 fixed its call tracker, which had waited for GS/OS inline calls
    # at the wrong return address and so never printed the returns of the calls
    # beneath them.  An A/B build of the old tracker reproduces 62/1236 on the
    # same boot; the 22 newly visible failures are 18 NewHandle err=$0201 and 4
    # tool $2111 err=$1101.  The hash, writes and distinct are unchanged.  A little headroom is left so that an
    # unrelated ROM/config difference does not turn into a red gate, while a
    # real regression -- the 35,809-failure boot this repository recorded on
    # 2026-08-11 -- is caught by three orders of magnitude.
    boot_image = _boot_image()
    if boot_image is not None:
        register(Scenario(
            name="gssquared_boot_behavioral",
            description=("gssquared boots the reference image to a live desktop: "
                         "verdict, progress signals and toolbox-error budget all gated"),
            method=CompareMethod.EMULATOR_BOOT,
            baseline=str(boot_image),      # boot scenarios read `candidate`;
            candidate=str(boot_image),     # baseline present so the skip check works
            skip_if_missing=not bool(os.environ.get(BOOT_IMAGE_ENV)),
            proof_level=ProofLevel.BEHAVIORAL,
            emulator_options={
                "deterministic": True,     # pins seed + faketime + 600 frames
                "timeout_seconds": 120,
                "require_progress": True,  # INT-15: reject a truncated run
                "max_tool_errors": 102,    # INT-11: measured baseline 84 (was 62 under a tracker bug; same +18 headroom)
                "expected_shr_hash": "2E304BF0147B220A",
                # INT-16 / LOOPA-09: the oracle the golden was measured with,
                # stored beside it and compared on every run (audit A26: it was
                # computed and discarded).  Fields are the emulator's own
                # `A2GSPU PINS:` line: exe= is the house-FNV of the executable,
                # recomputed by the driver over the launched file.  A different
                # binary reports "identity-mismatch: re-bless needed" -- never
                # a pass.  To re-bless: run this scenario on the new binary,
                # confirm the hash above still holds, add its identity here.
                "expected_identities": [
                    {"pins_exe": "11D522E1D6484289",    # 0.11.1881+813914fe, measured 2026-10-22
                     "rom": "131072/4E6B6EE5B32F63CF",
                     "build": "0.11.1881+813914fe"},
                    # Re-blessed 2026-10-24 for the LOOPA-07 relink (fork 6f8ef9f0
                    # sources; the build string is the stale configure-time stamp
                    # cac3acdb).  Measured on this binary before adding it: same
                    # SHR hash 2E304BF0147B220A, same 84 failing toolbox returns,
                    # same ROM, status prompt-reached.  Only the executable changed.
                    {"pins_exe": "631984C6A3161D7B",
                     "rom": "131072/4E6B6EE5B32F63CF",
                     "build": "0.11.1892+cac3acdb"},
                    # Re-linked again 2026-10-25 (audit): a full rebuild of the fork at 6f8ef9f0
                    # in its own build dir; the build string is still the configure-time stamp.
                    # Measured on this binary (GSSquared.exe sha256 3E5AC642F1508194...) before
                    # adding it: same SHR hash 2E304BF0147B220A, same 84 failing toolbox
                    # returns of 1269, same ROM, status prompt-reached.  Only the executable
                    # changed.
                    {"pins_exe": "CD435E832E8FB913",
                     "rom": "131072/4E6B6EE5B32F63CF",
                     "build": "0.11.1892+cac3acdb"},
                ],
            },
            metadata={
                "ledger": "INT-10, INT-11, INT-15, INT-16, INT-23",
                "image_env": BOOT_IMAGE_ENV,
                "preconditions": ("cold BRAM (fresh cwd per run) and a pinned frame "
                                  "count; the hash is a function of both"),
                "measured": "600f: distinct=32, 39710 SHR writes, 84/1269 failing returns (62/1236 before gssquared-fork e68c82e5)",
            },
        ))

    # M1a — testrom round-trip scenario
    #
    # gstestrom provides a same-author source+binary pair (testrom.asm
    # assembled by Merlin32 → fullrom2.bin) which is the smallest
    # available complete round-trip fixture.  Registered here to serve
    # as the first real methodology exercise.
    #
    # Expected current state: DIFFERS (~410 bytes).  The gap needs
    # per-diff classification per docs/design/DEBUG_ROADMAP.md;
    # until that's done we tolerate the diff but require it remain
    # stable (no new bytes drifting).  When all diffs are classified
    # + justified, switch tolerance_expected_improvement=True and
    # begin byte-identity or semantic-equivalence gate.
    testrom_fixture_dir = REPO_ROOT / "misc" / "gstestrom-main"
    if (testrom_fixture_dir / "testrom.asm").exists() and \
       (testrom_fixture_dir / "fullrom2.bin").exists():
        # The shipped 2KB region lives at offset $F800 in the first 64KB
        # half of fullrom2.bin; we pre-extract it as part of the build
        # to build/gsos_acceptance/testrom/testrom_shipped.bin.  The candidate
        # is build/gsos_acceptance/testrom/testrom_rosetta.bin produced by
        # asmiigs + linkiigs --format binary.
        register(Scenario(
            name="m1a_testrom_shipped_vs_rebuilt",
            description="testrom.asm rebuilt via Rosetta matches fullrom2.bin[0xF800:0x10000]",
            method=CompareMethod.BINARY,
            baseline=str(REPO_ROOT / "build" / "gsos_acceptance" / "testrom" / "testrom_shipped.bin"),
            candidate=str(REPO_ROOT / "build" / "gsos_acceptance" / "testrom" / "testrom_rosetta.bin"),
            skip_if_missing=True,   # build artifacts may not exist in a fresh clone
            # Ratchet: ASM-FIX-001 Phases 1+2+3 all landed (BRA + all
            # conditional branches + cascading fixed-point iteration).
            # Structurally, IRQHNDL vector position went from shipped+8
            # to shipped+2 bytes — all branch pessimization removed.
            # The residual 2-byte shift is a source/binary divergence
            # in the fixture itself: current testrom.asm uses
            # `lda $E0C000` (4 bytes) while shipped used `lda $C000`
            # (3 bytes), twice.  See ASMIIGS_BRANCH_RELAXATION.md
            # "Residual 2-byte shift" section.  The ~360 total diff
            # bytes are label-alignment artifacts propagating from
            # that 2-byte code shift; not recoverable on the Rosetta
            # side.  Budget 400 keeps catching any real regression.
            allowed_diff_bytes=400,
            # Ratchet — not full byte-diff.  Matches shipped bytes
            # within 400-byte budget (currently 362); the residual is a
            # fixture source/binary divergence documented in the gap
            # catalog, not a Rosetta bug.  Would graduate to BYTE_DIFF
            # if allowed_diff_bytes dropped to 0.
            proof_level=ProofLevel.RATCHET,
            metadata={
                "milestone": "M1a",
                "methodology_leg": "1 (byte-or-process-identical output)",
                "current_state": "DIFFERS ~362 bytes; residual is source/binary divergence in fixture (lda $E0C000 vs lda $C000) not recoverable in Rosetta. All branch-pessimization closed via ASM-FIX-001 Phases 1+2+3.",
                "gap_catalog": "(inline — see current_state; detailed catalog is internal)",
                "fixture_source": "misc/gstestrom-main/ (Jawaid Bazyar, same author for source + binary)",
            },
        ))
