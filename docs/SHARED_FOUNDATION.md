# Shared foundation — multi-consumer contract

Rosetta is a **shared Apple II / IIgs toolchain**, not the private build system of
any single product. Assembler, linker, compilers, disk tools, and CIDAR serve
many concurrent projects. This document is the standing rule for anyone — human
or agent — editing this tree, including when the session was opened from a
product repo (for example `a2engine`) so that product needs can drive the work.

**Companion:** the emulator/oracle half of the closed loop lives in
`gssquared-fork` — see that tree’s `Docs/SHARED_FOUNDATION.md`. Together they
are the foundation layer; product trees consume them and must not own their
public contracts.

---

## Why product sessions edit this repo

Enhancements and bug fixes are often discovered while building a *demanding
consumer* (cycle-accurate gates, silent mis-assembles, OMF round-trips, disk
images that must boot). Working **in context of that consumer** is intentional:
the fix is measured against a real need.

That does **not** make Rosetta a product-specific fork. The consumer is a
stress test and a regression client. The API, CLI behaviour, diagnostics, and
defaults remain **general toolchain behaviour**.

---

## Corpus-informed architectural refinement (owner direction, 2026-10-16)

CIDAR, Rosetta and GSSquared-fork also form a reasoning loop: ingest and
understand historical software, extract its contracts, propose improved forms,
build them, expose their execution, challenge them adversarially, and return
findings to the specifications and primitive libraries. The long-horizon
feedstock includes Asimov and Internet Archive material; whole-archive ingestion
is a goal, not a completed feature or a reason to start bulk acquisition.

**Prevalence is not optimality.** Many copies can reflect shared ancestry or
1980s/1990s boilerplate. Track lineage separately from independent witnesses.
Agents should reason about necessary behavior, historical constraints and
cross-routine opportunities, then refine, fuse, specialize or replace forms
when evidence supports it. An atomic primitive has a coherent independently
testable contract; it need not be the smallest instruction fragment.

Keep faithful recovery and deliberate architectural evolution distinct:
MODE B retains its byte-identical recovery invariant; MODE S can distil source
without a binary round trip. A changed implementation is a separate candidate
whose contract, behavior and costs need evidence. Ground-truth source used to
score blind recovery must stay distinct from evidence supplied to source-aware
understanding; report those evaluation modes separately.

Rosetta owns build/recovery provenance and curation; GSSquared owns general
machine observations and interventions; consumers supply layouts and workloads.
Toolchain design should preserve source-to-emitted-code-to-loaded-image identity
and make diagnostics actionable through the agent interface. An observability
gap belongs in its owning foundation rather than a product-specific workaround.
The emulator's review is `Docs/AGENTIC_ORACLE.md` section 10 in its tree.

Review new or revised toolchain features for explainability inside Rosetta too:

- Expose relevant intermediate artifacts and decisions: preprocessing/macro
  expansion, CPU-width assumptions, recovered code/data classification,
  compiler IR/optimization steps, symbol/archive selection, relocations and
  final layout. Bind them to inputs, tool/options and output identity. These
  are review targets; existing coverage is partial, not a complete pass trace.
- Make transformations explain their preconditions, affected source/IR and
  emitted result where supported. An agent must be able to investigate why a
  form was selected, a rewrite was skipped or a construct was refused; record
  unavailable explanations as gaps rather than plausible inferred answers.
- Keep deterministic build/recovery operations callable independently of agent
  reasoning. Provide discoverable, bounded structured results and durable
  artifacts where useful, with located diagnostics and explicit failure state.
  Preserve counterexamples so another agent can reproduce and challenge a
  decision without relying on a prior conversation.

The canonical primitive selection/promotion rules are
[`stdlib/primitives/CURATION.md`](../stdlib/primitives/CURATION.md#measured-refinement-and-promotion-owner-direction-2026-10-16).
They preserve useful tradeoffs, counterexamples and tested-domain limits.
Future automatic selection or fusion must check ABI, clobbers, CPU mode,
aliasing, lifetime, interrupt/reentrancy and memory-placement preconditions
as applicable, retain a reproducible selection record, and validate affected
callers. Existing MPW-IIGS/ORCA compatibility and opt-in extension rules still
govern changes to compiler behavior and defaults.

## Known consumers (non-exhaustive)

These trees (and others under the same programme) depend on Rosetta remaining
stable and general:

| Consumer | Typical use of Rosetta |
|---|---|
| **a2engine** | `asmiigs` for 6502/65C02 engine builds; round-trip of generated tables |
| **a2tile** | assembly / measurement pipelines; shared rail with gssquared |
| **a2os** / Pilot / GS/OS work | `cciigs`, `asmiigs`, `linkiigs`, reassembly |
| **a2gpu** / **a2vga** / A2GSPU | closed-loop bring-up with Rosetta + gssquared |
| Title archaeology / CIDAR | `deasmiigs`, disk tools, equates, validation |
| Standalone IIgs / ProDOS tooling | the same CLIs without any of the above |

A green gate in one product is **necessary evidence**, not **sole ownership**.

---

## Standing rules when changing this tree

### Product and release standard (maintainer direction, 2026-09-05)

Rosetta is intended to be a modern cross-platform IIgs toolchain with backwards
compatibility for MPW-IIGS and ORCA/M syntax and the GS/OS workflows built on them.
The target is capability and quality of life equal to or better than existing
IIgs toolchains. That is a release objective to demonstrate, not a claim that
the present tree has already met it.

Acceptance therefore has three independent parts:

- **Compatibility and correctness:** assemble representative MPW-IIGS/ORCA/M
  sources, consume compatible OMF objects/libraries, preserve required loader
  behavior, and compare emitted code, relocation semantics, and executed values.
  Explain every intentional baseline change at the record or byte level.
- **Modern usability across hosts:** build and install on supported platforms;
  exercise packaged tools, templates and runtimes; provide useful diagnostics,
  stable exit codes, reproducible output, and straightforward editing/debugging
  workflows. Measure improvements with representative tasks, not feature counts.
- **Closed-loop development:** Rosetta and GSSquared-fork must support the full
  edit/build/load-or-boot/observe/assert/debug cycle. Demonstrate the loop with
  observable guest behavior and failing negative controls. Simulator-only
  execution, successful assembly, or an emulator completion message alone does
  not establish this acceptance criterion.

GSSquared-fork is deliberately an instrumented agent-facing emulator. Black-box
behavior is a defect in the combined toolchain, not an acceptable emulator
limitation. An agent must be able to control execution, inspect relevant guest
state, retrieve traces and coverage with their provenance, and obtain actionable
crash, timeout, loader and assertion diagnostics. Retain enough evidence from a
failed run to reproduce and investigate it. If a required observation or control
is missing, record and address the gap in its owning component and add a
closed-loop regression; do not treat missing evidence as a passing result.

Existing tools and real GS/OS programs are compatibility references and
comparison baselines. A green local suite is one piece of evidence; it does not
by itself establish parity, superiority, or production readiness.

### Shared implementation rules

1. **Product-aware, not product-only.** Use the current product's failures to
   find and validate defects. Design the fix for every consumer of the tool.

2. **Do not bake product layout into the toolchain.** No hard-coded a2engine
   memory maps, session paths, gate names, or single-project defaults in
   `asmiigs` / `linkiigs` / compilers / disk tools. Project-specific policy
   belongs in the product’s build scripts.

3. **Prefer fail-loud over silent success.** Silent zero operands, missing
   diagnostics, and “OK” on no-ops break every consumer equally. Clear errors
   and stable exit codes are part of the public contract.

4. **Regression surface is multi-project.** Prefer foundation-local suites
   (CTest, `value_harness`, app tests) plus, when the surface is shared, at
   least one non-driving-consumer path or a general corpus case. Do not ship a
   change that only “works for the demo that found it.”

5. **Do not quietly demote IIgs / 65816 for IIe convenience.** a2engine and
   similar products often stress 6502/65C02 and Merlin-style assembly. That must
   not regress OMF, ExpressLoad, 65816 modes, GS/OS-oriented tools, or
   `cciigs`/`linkiigs` contracts used by a2os and closed-loop work. Mirror the
   gssquared rule: **IIe-green is not ship-green** when the code path is shared.
   (Emulator dual-platform detail lives in gssquared-fork’s
   `Docs/SHARED_FOUNDATION.md` — that lesson already cost real IIgs logic.)

6. **Keep the closed loop general.** The Rosetta ↔ gssquared loop (assemble →
   load/boot → observe → assert) must stay usable for GS/OS, hardware work, and
   game engines alike. New flags or modes earn their place as **documented
   general capability** (or stay explicitly opt-in).

7. **Upstream / publish hygiene.** Public surfaces and release artefacts must
   not absorb private product paths, session IDs, or unowned content. Treat
   multi-project use as the reason the interface stays clean.

---

## Recommended asmiigs flags by use case

| Use case | Flags |
|---|---|
| **Flat bin, 65C02 (e.g. a2engine)** | `--cpu 65C02 --format bin --strict-symbols` |
| **Flat bin, 6502** | `--cpu 6502 --format bin --strict-symbols` |
| **OMF / 65816 / GS/OS** | `--cpu 65816 --format omf --strict-symbols` and **`--warn-mode`** |
| **Symbol map for harnesses** | `--debug-file out.dbg` (final addresses after settle) |

**Why `--strict-symbols`:** without it, unresolved symbols assemble as **zero**
and MULTIDEF freezes the first definition — both exit 0. Product builds must
not re-implement that gate by grepping stderr.

The ORCA RECORD regression `asmiigs_orca_record_with` exercises
`--strict-symbols`. The historical flag collision that made this combination
unusable was corrected under ledger **ASM-07**; its old warning is not a
current restriction. Keep the flag enabled for consumer builds.

**Why `--warn-mode` on 65816:** immediate width is tracked lexically via
REP/SEP. A subroutine defined after `SEP #$30` but entered via `JSL` while the
machine is still 16-bit assembles 8-bit immediates (and can swallow the next
opcode as a high byte). `--warn-mode` reports truncation and **cross-width
JSR/JSL** at the call site. Fix with `LONGA`/`LONGI` at the target, or place
the routine above the SEP. Default remains warning-only so byte-identity
corpora stay stable.

**`DS count[,fill]`:** The optional fill is honored; bare `DS n` emits zeros.
Inside a `DSECT` or `RECORD`, reservation/fill directives advance the layout
without emitting bytes (**ASM-04**, `asmiigs_dsect_emits_nothing`). Resolved
negative or oversized counts are errors on the final pass (**ASM-16**).
Forward-reference layout estimates are checked after resolution.

**Immediate selectors:** For ORCA-compatible `#<`, `#>` and `#^`, select by
shifting 0, 8 or 16 bits, then emit the operand width selected by `LONGA` or
`LONGI`. `LDA #<$1234` under `LONGA ON` correctly emits `A9 34 12`; the selector
does not force an eight-bit instruction. This corrects the historical ASM-22
interpretation; `asmiigs_immediate_selectors` checks local, imported and absolute
operands through linking and execution. See **ASM-SELECT** in the acceptance
queue and ORCA `FSntx.asm` lines 4674–4719 in the active ledger.

---

## How this pairs with gssquared-fork

```
edit source  →  Rosetta (asmiigs / cciigs / linkiigs / diskiigs / …)
                    ↓
              binary / disk image
                    ↓
              gssquared-fork (CTRL rail / headless SPIKE)
                    ↓
              measured verdict back to the product gates
```

- **Rosetta** answers: “Did we build what we meant?”
- **gssquared-fork** answers: “Does the machine behave as claimed?”

Bugs found while product-building are fixed **here** (or in the emulator) rather
than papered over in product trees — so every consumer inherits the fix. Record
cross-project findings in the product that found them *and* leave a durable
regression in the foundation when possible.

### What the loop actually is today (audited 2026-08-28)

State this plainly so nobody builds on a stronger assumption than the evidence
supports. Full findings: **Phase 7** of the maintainer audit ledger in the private development repository.

- **It is wired and gated** (since 2026-08-28). Three registered CTests reach the
  emulator: `gssquared_boot_behavioral` (golden SHR hash, progress signals and a
  toolbox-error budget, with three verified negative controls), `ctrl_session`
  (drives the CTRL rail, writes guest RAM and reads it back, and requires a wrong
  assertion to actually FAIL), and `rt_fixed_fmul_value`. Before that, exactly one
  test reached the emulator and it bypassed the driver entirely.
- **`GSDIAG: status=OK` is a completion verdict, not a success oracle.** It is
  reported for runs that never mounted an image, ran one frame, or failed an
  injection. Rosetta no longer branches on it alone: the toolbox-error stream is
  parsed (**INT-11**) and a run that made no observable progress is
  `budget-exhausted`, not success (**INT-15**).
- **`--coverage` is load-bearing** (**INT-12**/**INT-13**): execution evidence now
  outranks the heuristics, and `test_coverage_contract` asserts that it changes the
  recovered source *in a named way* — with a negative control that fails 6 of 11
  assertions against the pre-fix binary. **GSQ-04** consumed-byte marking and **GSQ-05** relocated/SUPER mapping
  are Accepted (2026-09-06 CT); keep A2COV1 unbound-OMF refuse and foreign-file
  INTERSEG refuse. Scope remaining caveats to multi-file overlays only.
