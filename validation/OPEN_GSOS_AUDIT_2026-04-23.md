# OpenGSOS Closed-Loop Audit - 2026-04-23

## Executive Finding

Rosetta is in a good toolchain state, but OpenGSOS is not yet a closed-loop
validation artifact. The current green gates prove that much of the toolchain
is mechanically healthy. They do not yet prove byte-identical, process-
equivalent, behaviorally equivalent, or annotation-complete GS/OS 6.0.1 source.

Post-audit baseline:

- `ctest -C Release --output-on-failure`: 85/85 passing.
- `asmiigs_corpus_gsos_601`: 557/557 filtered assembly master files assemble.
- `scripts/differential/run_all.py --verbose`: 2/2 scenarios pass.
- `docs/source/annotated/COVERAGE_INDEX.md`: 0 files at 5/5 annotation quality.

The important distinction: the assembly corpus is a syntax/mechanics gate. It
is necessary for OpenGSOS, but it is not the OpenGSOS proof artifact.

## Scope and Taxonomy Gap

The repository currently has several source counts in active use:

- `docs/source/IIGS.601.SRC_ORIGINAL`: 1415 files measured in the checkout.
- `docs/source/annotated/COVERAGE_INDEX.md`: 1414 total source files.
- `docs/FILE_LOCATION_MAP.md`: 1415 files.
- `asmiigs_corpus_gsos_601`: 557 filtered assembly master files.
- Strategic docs and roadmap language: 555 OpenGSOS files.

This is a blocking ambiguity for closed-loop validation. OpenGSOS needs an
explicit manifest that separates:

- the validation target files,
- support/include/generated files,
- non-assembly sources requiring compiler/resource validation,
- documents or archival material outside the validation target.

Without that manifest, percent-complete and "all files validated" claims are
not falsifiable.

## Toolchain Baseline

Green:

- Unit and integration tests pass after the audit fix.
- The filtered GS/OS assembly corpus remains at 557/557 assembling.
- GNO corpus gate also passes.
- Differential harness runs and reports two passing scenarios.
- Differential harness proof requirements now have a CTest contract:
  `differential_harness_requires_proofs` expects the OpenGSOS-grade proof
  command to fail until byte-diff and behavioral scenarios exist.

Limits:

- The 557/557 gate is not byte identity, link identity, boot identity, or
  behavior identity.
- The differential suite has one infrastructure self-test and one testrom
  scenario. testrom is useful, but it is not a GS/OS 6.0.1 source module.
- Current behavioral emulator support is stub/skippable. A green harness can
  still mean "no real behavior was executed."
- C, Pascal, Rez, and other non-assembly files in the source archive are not
  covered by the assembly corpus gate.

## Fix Applied During Audit

Branch relaxation had a real logic bug. Absolute low-address numeric `EQU`
constants were being shifted if their value fell inside a broad "code range"
heuristic. A minimal repro was:

```asm
        ORG $0000
start   BRA target
absval  EQU $0100
        DC I2'absval'
target  NOP
        END
```

Before the fix, relaxed output emitted the constant as `$00FF` instead of
`$0100`.

Changes made:

- `apps/asmiigs/src/codegen.c`: branch relaxation now honors `SYMF_ABSOLUTE`
  before any equate-shift fallback. Small numeric equates stay pinned; the
  code-range fallback remains only for non-absolute equates that still lack
  segment metadata.
- `apps/asmiigs/src/dir_symbol.c`: relocatable `EQU` and `GEQU` definitions now
  retain segment metadata.
- `apps/asmiigs/tests/integration/valid_65816_relax_absolute_equate.s` and
  `apps/asmiigs/tests/run_relax_absolute_equate.cmake`: new binary-level
  regression, expecting relaxed bytes `80 02 00 01 ea`.

Side effect:

- Several M1 ratchet budgets moved to corrected baselines because previous
  smaller sizes were partially produced by unsafe absolute-equate shifting.
  Current baselines are Serial FILLTO overflow 358 bytes, AD3.5Driver 28162
  OMF bytes, and Applesoft 32693 OMF bytes.

## Findings

### P0 - No Real GS/OS Module Is Closed-Loop Complete

OpenGSOS requires a per-module evidence chain: source inventory, build command,
rebuilt artifact, shipped artifact, byte/process comparison, divergence record,
behavioral scenario, Pass 1 CIDAR output, Pass 2 annotation, and regression
fixture. No real GS/OS 6.0.1 module currently has that complete chain in the
repo. M1a testrom is a useful rehearsal, but it is external to the GS/OS source
corpus.

### P0 - Behavioral Validation Is Not Yet a Hard Gate

The differential harness can pass with no emulator-backed behavior. The current
emulator integration is intentionally stub/skippable, and `run_all.py` does not
currently enforce a minimum number of real validation scenarios for an
OpenGSOS-grade run.

### P0 - Byte or Process Equivalence Is Missing for the Corpus

557/557 assembly success says source parses and emits an OMF. It does not say
that the output matches shipped GS/OS 6.0.1 bytes or an approved process-
equivalent artifact. This is the main gap between "Rosetta can assemble the
corpus" and "OpenGSOS is validated."

### P1 - Annotation Coverage Is Far Below the OpenGSOS Bar

The coverage index reports 0 files at 5/5. Dimension coverage is also sparse:
How complete 82, Why complete 4, History complete 12, Diagrams complete 66.
Only one Pass 2 JSON was found under annotated source, and it is for testrom.
That means the human-readable validation layer has not yet started at the
scale required by the closed-loop methodology.

### P1 - Serial Is Still a Tolerated Failure, Not a Proof Artifact

`asmiigs_m1b_serial_fillto_budget` passes as a ratchet, but the source still
overflows its final `FillTo` by 358 bytes after the absolute-equate correction.
That means Serial cannot yet produce a final byte-diff candidate from this
path. Treat it as a live mechanics gap, not a module success.

### P1 - Non-Assembly Source Paths Need Their Own Corpus Gates

The source archive includes C, Pascal, Rez, headers, macros, and files without
extensions. The compilers and resource compiler have tests, but the OpenGSOS
source archive does not yet have a comparable target-specific build/validation
matrix for those inputs.

### P1 - Validation Documents Are Out of Date

Examples observed during the audit:

- `docs/STATUS.md` said 78/78 passing before this audit; current baseline is
  85/85.
- older hardening docs still advertise 50/50 or zero known bugs.
- comments around M1 ratchets were tied to pre-correction size baselines.
- `validation/VALIDATION_LOG.md` still framed validation around ROM4 and listed
  no open issues before this audit.

### P2 - Disk and Long-Tail Title Coverage Remain Deferred

The K-series disk-method gaps remain a separate validation risk: WOZ/GCR/RWTS,
quarter-track behavior, softswitch timing, copy-protection patterns, SmartPort,
2MG handling, and fixture hardening. These do not block the first OpenGSOS
source module, but they do block broad title-grade regression confidence.

## Logic, Mechanics, Syntax, and Gap Matrix

| Area | Current State | OpenGSOS Risk |
|------|---------------|---------------|
| Logic | Branch relaxation absolute-equate corruption fixed during audit | Medium: more source-specific equivalence bugs may be hidden by syntax-only gates |
| Mechanics | 557/557 filtered assembly files assemble | High: assembly success is not byte/process equivalence |
| Syntax | MPW/ORCA-M coverage is broad enough for the filtered corpus | Medium: non-assembly and resource paths need target-specific gates |
| CIDAR | Pipeline exists and testrom has Pass 2 work | High: real GS/OS Pass 1/Pass 2 coverage is not yet present |
| Behavioral validation | Harness exists, emulator path is stub/skippable | High: no hard behavioral proof yet |
| Documentation | Strategic docs are clear, status docs drift | Medium: stale status can create false confidence |
| Scope control | 555/557/1414/1415 counts conflict | High: completion cannot be audited without a manifest |

## Recommended Next Sequence

1. Create an OpenGSOS manifest with one row per validation target and explicit
   taxonomy for support files.
2. Add proof-level labels to tests: syntax, ratchet, byte-diff, process-
   equivalent, behavioral, annotation.
3. Require the differential harness to fail OpenGSOS gates unless a minimum
   number of non-skipped real scenarios execute.
4. Finish one real GS/OS module end to end before scaling. The chosen module
   should produce a shipped-vs-rebuilt comparison and a Pass 2 annotation.
5. Keep Serial as an active M1b mechanics target, but do not count it complete
   until the 358-byte FILLTO overflow is closed or explained by an approved
   process-equivalence record.
6. Add target-specific gates for non-assembly source classes.
7. Update `docs/STATUS.md`, `docs/source/annotated/COVERAGE_INDEX.md`, and the
   roadmap after the manifest lands so all progress metrics use one vocabulary.

## Evidence Commands

```powershell
ctest -C Release --output-on-failure
# 85/85 passing

ctest -C Release -R "asmiigs_relax_branches|asmiigs_corpus_gsos_601|asmiigs_m1b_serial_fillto_budget" --output-on-failure
# 6/6 passing

python scripts\differential\run_all.py --verbose
# 2/2 passing: harness_self_test and m1a_testrom_shipped_vs_rebuilt

ctest -C Release -R asmiigs_corpus_gsos_601 -V
# Corpus result previously observed: 557/557 pass, 0 inc-fail, 0 real-fail
```
