# Differential Testing Harness (M0.5)

This directory holds the **differential testing infrastructure** for
Rosetta's closed-loop methodology. It compares Rosetta-built candidate
artifacts against locally-supplied reference baselines to catch
regressions before they ship. The harness plumbing and the
infrastructure-level self-test run in the serial CTest gate (proven
green); the M1a testrom **ratchet** scenario is registered there too but
is conditional on its fixture — it only registers when the testrom
source/binary pair is present and skips when the build artifacts are
absent. The emulator-backed **behavioral** scenarios are still stubs
that land per the roadmap (planned).

See also:
- [`../../docs/design/DEBUG_ROADMAP.md`](../../docs/design/DEBUG_ROADMAP.md) — Iteration 5 (byte-diff gate), "Modern closed-loop realization: the differential harness" (also Iteration 7 emulator execution gate, Iteration 8 fuzz / community feedback)
- [`../../ROADMAP.md`](../../ROADMAP.md) §Milestone sequence (M0.5 — differential testing infrastructure)

## What lives here

| File | Purpose |
|---|---|
| `binary_compare.py` | Raw-byte comparison + region classification |
| `omf_compare.py`    | OMF-semantic comparison (via `deasmiigs --compare`) |
| `disk_compare.py`   | Disk-image filesystem comparison (via `diskiigs`) |
| `cidar_accuracy.py` | Source-recovery accuracy vs ground-truth names (CIDAR name-recovery measurement; hardware-equate substitution counts as a semantic match) |
| `emulator.py`       | Abstract emulator driver + discovery (GSplus/KEGS/MAME stubs) |
| `scenario.py`       | Scenario framework: `CompareMethod` + `ProofLevel` + register/runner |
| `scenarios_smoke.py`| Built-in scenarios: `harness_self_test` + M1a testrom round-trip (`m1a_testrom_shipped_vs_rebuilt`, ratchet, skip-if-missing) |
| `extract_testrom_shipped.py` | Extracts the shipped 2 KB testrom region (`$F800`–`$FFFF`) from `fullrom2.bin` for the M1a ratchet comparison |
| `run_all.py`        | Entry point for CTest + CLI |
| `run_require_proofs_check.cmake` | CTest helper: asserts `--require-proofs` rejects a proof-short run (exit 3) and a malformed count (exit 2) |

## Running the harness

```bash
# Run all registered scenarios (this is what CTest calls)
python scripts/differential/run_all.py

# Detailed output
python scripts/differential/run_all.py --verbose

# List all scenarios without running
python scripts/differential/run_all.py --list

# Report which emulators are detected on this system
python scripts/differential/run_all.py --discover-emulators

# Require acceptance-grade proof levels; exits 3 if the proof inventory is short
python scripts/differential/run_all.py \
    --require-proofs byte-diff=1 --require-proofs behavioral=1
```

CTest integration: two top-level entries wire the harness into the
serial gate — `differential_harness` invokes `run_all.py`, and
`differential_harness_requires_proofs` drives `run_require_proofs_check.cmake`
to assert the inventory gate rejects a proof-short run (exit 3) and a
malformed count (exit 2). The whole suite must return exit 0 for CI
green; skipped scenarios (missing fixtures, stub emulators) do not fail
the suite.

`--require-proofs LEVEL=N` is the acceptance-grade inventory gate: skipped
scenarios do not count, and `N` must be a non-negative integer. A plain
green scenario run still proves only harness health unless the required
proof levels are also present. `LEVEL` is one of the `ProofLevel` rungs
(low → high confidence):

```
 proof level      meaning                                     public status
 ───────────────  ──────────────────────────────────────────  ───────────────────────
 infrastructure   harness self-test / plumbing                 green in-gate (self-test)
 ratchet          within a shrinking tolerance budget          gated on local artifacts
 byte-diff        rebuilt bytes == shipped bytes (0 diff)      gated on local artifacts
 process-equiv    classified, evidence-backed divergence       gated on local artifacts
 behavioral       emulator-backed runtime proof                gated on emulator + image
```

## Adding a community-reported regression fixture

When a user reports a regression — "App X that worked on shipped GS/OS
no longer works on reference GS/OS 6.0.1 version N" — the workflow is:

1. **Reproduce** the report. Capture:
   - A minimal disk image or binary that exhibits the regression
   - The exact invocation that triggers it
   - Expected vs. observed behavior

2. **Commit the fixture** to a shared location:
   - Small fixtures (<100 KB): `tests/fixtures/regression/<yyyy-mm>-<issue>/`
   - Larger fixtures: reference an external disk-image location via
     environment variable; the scenario skips gracefully if absent

3. **Register a scenario** in an appropriate `scenarios_*.py`:

   ```python
   from .scenario import Scenario, CompareMethod, register

   register(Scenario(
       name="regression_issue_123_hyperstudio_stack",
       description="HyperStudio's stack-operation crashes reproduced by issue #123",
       method=CompareMethod.EMULATOR_BOOT,  # or BINARY / OMF / DISK
       baseline="tests/fixtures/regression/2026-04-issue-123/baseline.2mg",
       candidate="tests/fixtures/regression/2026-04-issue-123/candidate.2mg",
       skip_if_missing=True,
       metadata={
           "issue": "#123",
           "reporter": "username",
           "found_in_version": "refgsos-0.3.2",
       },
   ))
   ```

4. **Verify the scenario fails** on the regressing build and **passes**
   once the regression is fixed. Add to the M1-style gap catalog for
   the specific module(s) implicated.

5. **Commit the scenario** — it's now a permanent CI gate. Future work
   that touches the same code path will have to keep it green.

This is the **community-feedback flywheel** in operational form:
release → report → fixture → regression test → future-proof.

## Known-pathological apps to test (growing list)

Apps known to be sensitive to subtle GS/OS behavior — worth explicit
scenarios when/if they're available:

| App | Why it's pathological |
|---|---|
| HyperStudio | Stack operations, self-modifying dispatch |
| AppleWorks GS | Heavy ProDOS 16 / GS/OS transition code |
| HyperCard IIgs | Timing-sensitive animations, script interpreter |
| Paintworks Gold | SHR paint operations, pattern registers |
| Ultima series (various) | Copy-protected, monkeypatches GS/OS |
| Tower of Myraglen | Raster-timing games |

This list grows as the community reports what breaks.

## Emulator drivers

M0.5 ships **stubs** for three emulators:

| Driver | Status | Target invocation (future) |
|---|---|---|
| GSplus | stub + discovery only | batch-mode boot + state capture |
| KEGS | stub + discovery only | scripted stdin input + memory dump |
| MAME (apple2gs) | stub + discovery only | `-str <sec>` + Lua plugin for state |

Stub drivers report `exit_reason="stub"`, which the scenario runner
treats as **skip** — so scenarios that depend on emulator execution
don't fail CI when no real driver is yet implemented.

Concrete driver implementations land per the M1-forward roadmap; MAME
is the likeliest first target because its headless + Lua-scripting
story is strongest.

To point a driver at a specific emulator binary, set:

- `ROSETTA_EMULATOR_GSPLUS=/path/to/GSplus`
- `ROSETTA_EMULATOR_KEGS=/path/to/xkegs`
- `ROSETTA_EMULATOR_MAME=/path/to/mame`

## Design principles

- **Fail closed:** scenario failures hard-fail CI. Skips (for missing
  fixtures or stub drivers) are fine; ambiguous results are not.
- **Skip gracefully:** a scenario referencing fixtures that aren't
  present (optional community-supplied disks, emulators not installed)
  skips cleanly rather than forcing everyone to have the full corpus.
- **Compose over inherit:** scenarios compose the primitive comparators
  (binary / OMF / disk / emulator-boot) rather than subclassing a
  framework. Adding new compare methods is a matter of adding one enum
  value + one `_run_*` method.
- **Community-grown:** infrastructure is intentionally light; the real
  scenario corpus grows from M1-forward round-trips + user bug reports.
