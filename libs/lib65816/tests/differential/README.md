# 65816 differential harness - `lib65816` vs a second implementation

**Status (LOOP-04, 2026-09-06 CT):** wired as CTest `lib65816_cpu_differential`
(`scripts/differential/run_cpu_differential.py`). Builds both sides from this
directory; **skips (exit 77)** when GSSquared prebuilt libs or a C/C++ toolchain
are absent. Does **not** require emulator *source* on every checkout - only
`build/lib/libgs2_*.a` when the reference lane is present.
`ROSETTA_REQUIRE_GSSQUARED=1` turns that skip into a failure on oracle machines.

## Why this exists

`lib65816`'s instruction simulator is the backend of `tools/sim_runner.c`, which is the
backend of `tools/value_harness.py` - the **only C value oracle in the tree**. Nothing
had ever checked it against a second implementation. On 2026-08-28 it was, against the
65816 core in the paired `gssquared-fork` emulator.

## Results

| Run | identical | state-diff | cycle-only |
|---|---:|---:|---:|
| 2026-08-28 (pre SIM-01..06 fixes; noisy MVN/MVP steps) | 60 | 28 | 15 |
| 2026-09-06 CT (interruptible MVN/MVP; post SIM fixes) | 91 | 7 | 5 |
| **2026-10-23** (208 vectors, 16 MB reference, banks 0-3 digested; LOOPA-06) | **202** | **6** | **0** |

Evidence: `build-acceptance-20260905/loop04-diff/compare-20260906.txt`.

**2026-10-23 (LOOPA-06).** The 2026-09-06 table below is historical. Two of
its calls were wrong: the reference MMU was built with a 16 MB page, so every
bank folded onto bank 0 and bank-handling defects agreed falsely (audit A15),
and the MVN/MVP "Rosetta on X/Y" call rested on vectors that started with
X=$3000 under x=1, a state silicon cannot hold (A12, A16).  The six remaining
differences are all allowlisted in `scripts/differential/fixtures/cpu_differential_allow.json`
with a reason: three COP/BRK stop-policy rows, and three MVN/MVP rows where
lib65816 now steps 8-bit index registers as 8-bit values and the fork's
`move_memory` (since 4bcab908) still steps 16 bits -- a fork companion item.

Historical classification (2026-09-06), against the W65C816 datasheet:

| Vector class | Datasheet call | Notes |
|---|---|---|
| `TXS m16x8` | Rosetta | TXS always transfers full X in native; GSSquared truncates when X=1 |
| `MVP` X/Y (and MVN MEM digest) | Rosetta on X/Y | Block moves use 16-bit X/Y regardless of X flag; GSQ appears to touch only the low byte under M8X8. MEM digest mismatch on MVN still under investigation (harness/MMU write path) |
| `cyc XCE` / `cyc PLB` / PHB..PLD cycles | Rosetta | Confirms **GSQ-11** (XCE=1 should be 2; PLB=2 should be 4) |
| `ADC dec8 79+79` P (V) | Open | **SIM-05 remainder** - decimal V flag; A matches, V differs |
| `RTI native` cycles 6 vs 7 | Open | State matches; cycle only |
| `COP` / `BRK` | Intentional divergence | Rosetta **traps** (`SIM_STOP_BRK`/`COP`); GSSquared **vectors**. Not a silent NOP - stop_reason is set - but not silicon vectoring |

## Design

One shared vector table, included by both sides, so neither can drift:

| File | Role |
|---|---|
| `vectors.h` | 208 vectors from legal start states: instruction bytes, start registers, `P`, `E`, step count, plus the shared bank seed (`seed_any`) and code placement (`DIFF_CODE`, at `PBR:1000`). **The only file both sides share.** |
| `ros_side.c` | Links `lib65816_sim.h` directly. |
| `gsq_side.cpp` | Links the paired emulator's **prebuilt** static libraries - it does not rebuild that tree. |
| `RESULTS-2026-08-28.txt` | Historical pre-fix run. |
| `../../../scripts/differential/run_cpu_differential.py` | CTest entry: build, run, compare, skip-if-absent. |

Both sides print one canonical line per vector: `A/X/Y/S/D/DBR/PBR/PC/P/E`, cycle count,
and an FNV digest of **banks 0-3**, each seeded with a distinct pattern, so a read
or write in the wrong bank is a STATE difference.

### Coverage is measured by mutation

lib65816 forms effective addresses in several parallel places (per-opcode cases,
family handlers, shared helpers), so one vector per addressing mode does not reach
every code path.  Section 14 of `vectors.h` was derived by replacing the DBR term
with 0 at each of the 35 sites in `sim.c` in turn and adding a vector for every
site whose mutation left all vectors identical; the PBR terms (3 sites) were
measured the same way.  All 38 are now reached with a non-zero bank.  Repeat the
measurement when a new effective-address path is added:
`python -I scripts/differential/cpu_diff_site_mutation.py <repo> <workdir>/gsq.txt <scratch> dbr`
(then `pbr`), where `gsq.txt` is the reference output a normal run records.

### Step counts

`nsteps` is the number of `sim_step` / `execute_next` calls. For MVN/MVP, silicon
moves **one byte per execution** and leaves PC on the opcode until A wraps to
`$FFFF`. Rosetta now matches that interruptible model (LOOP-04, 2026-09-06); the
3-byte vectors correctly use `nsteps=3` and accumulate 21 cycles (7 per byte).

## Building and running

```bash
# Preferred: registered gate (skip-if-absent)
ctest -R lib65816_cpu_differential --output-on-failure

# Or directly
python scripts/differential/run_cpu_differential.py
```

Manual build lines remain in older notes; the Python runner is the supported path.

## Provenance

`gssquared-fork` is a **separate repository**. Nothing here modifies it, and
`gsq_side.cpp` links its prebuilt artefacts read-only. Where the two disagree,
check the datasheet rather than assuming either side. Functional 65816 coverage
on the emulator side remains **GSQ-10** (cycletest816 is cycles-only).
