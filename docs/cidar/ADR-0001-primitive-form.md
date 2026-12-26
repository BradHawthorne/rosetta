# ADR-0001 — CIDAR primitive representational form: two-layer {canonical SPEC + best-fit impl}

**Status:** Accepted · **Date:** 2026-06-27 · **Scope:** the CIDAR primitive library (`stdlib/primitives/`)
+ the `/cidar` DISTILL phase. **Lite-ADR.**

## Context

The `/cidar` DISTILL phase distils reusable primitives recognized during source recovery into an owned
library. The recovery corpus spans two kinds of leg:

- the **GS/OS leg** — 6502/65816 idioms we can re-author directly as callable 65816 macros;
- the **Mac legs** (System 7.1, Copland) — **68k source whose value is the LOGIC/BEHAVIOR, not portable
  code** (how a WDEF dispatches, how the Appearance Mgr resolves a theme, region-clip, …).

The original entry shape was **single-form** (one asm macro per entry). That cannot hold a Mac-leg
behavior primitive: there is no useful 68k macro to ship, and **68k→65816 is never a translation — it is a
re-implementation from the understood algorithm.** The thing that crosses the ISA gap is the
**UNDERSTANDING**, not the code.

## Decision

**Each library entry is TWO LAYERS, tagged `{level, form}`:**

- **LAYER 1 — CANONICAL SPEC** (language-neutral, ISA-neutral, durable): ALGORITHM / DATA MODEL /
  INVARIANTS / EVIDENCE / PROVENANCE. For the Mac legs this is the **PRIMARY** deliverable (the behavior
  understanding); it is also the recognition vocabulary and the design corpus that informs Orchard.
- **LAYER 2 — BEST-FIT IMPL** (zero-or-more), chosen by the primitive's **level**:
  - HOT/LOW-LEVEL **kernels** (math, blit, pixel, tight loops) → an **asmiigs** macro, hand-authored from
    the spec (68k = reference only).
  - **manager / dispatch / defproc / HI-behavior** logic → **cciigs C** (default — the back-end + the
    C-defproc capability already live there) or **pciigs Pascal** (when the primitive is an
    Inside-Macintosh-shaped interface/record, cleaner in Pascal), via the **pascal ABI** (callee-pops,
    L→R — the authentic toolbox idiom; the `pascal` keyword + `__saveds` bridge C→toolbox).
  - Mac behavior primitives may land **spec-only first** (`form: spec-only`) and acquire an impl ON DEMAND
    when Orchard needs it callable.

**Tags.** `level ∈ {kernel, structural, manager, hi-behavior}`; `form ∈ {asm, c, pascal, spec-only}` (an
entry may carry multiple impl forms).

**Form-by-level mapping:** kernel → `asm`; structural/manager → `c` (default) / `pascal` (IM-shaped
record) via the pascal ABI; hi-behavior → `c` defproc or `spec-only`-first.

**Cross-leg merge.** Curation **reasons PER-FORM** (the SPEC and each impl form judged separately), and a
Mac **SPEC** + a GS/OS **IMPL** of the *same behavior* **CONVERGE into one owned primitive** (spec unified,
best impl kept). That merge is **Orchard assembling itself** — Mac HI behavior × GS/OS guts — and falls out
of normal self-organizing housekeeping, not a special command.

## Alternatives considered (and why rejected)

- **Single-language asm-only** (the original shape). Rejected: cannot represent a Mac-leg behavior
  primitive (no portable 68k macro; translation is the wrong frame), and asm is the wrong fit for
  manager/defproc dispatch logic where the toolbox idiom is the pascal-ABI call.
- **C-only** (re-author every primitive in cciigs C). Rejected: a hot kernel (blit/multiply/pixel loop)
  in C abandons the hand-tuned 65816 form that is the whole point of a kernel; uniformity would cost the
  thing the kernel exists for.
- **Pascal-only** (everything in pciigs Pascal). Rejected: same kernel cost as C-only, and forces an
  IM-record idiom onto primitives (kernels, dispatch) where it does not fit.

**Why this shape wins:** **fit beats uniformity** — the impl is chosen to match the level. **The SPEC
crosses the ISA gap** — the durable, reusable artifact is the language-neutral understanding, so it is
LAYER 1 for every entry and the sole deliverable for Mac behavior. The **pascal ABI is authentic AND
already built** (the cciigs `pascal`/`__saveds` defproc capability exists), so manager/defproc logic lands
in the toolbox-native idiom without inventing anything.

## Consequences

- INDEX.md gains **Level + Form** columns and a two-layer entry-format description; CURATION.md reasons
  per-form + handles the cross-leg spec↔impl merge; a new `hi/` domain holds Mac HI behavior specs.
- The two seed kernels (`prim.system.blockmove`, `prim.math.mul_shiftadd`) carry a co-located canonical
  SPEC and are tagged `{kernel, asm}`; they still assemble green (byte-identical OMF).
- A Mac-leg **spec-only demonstrator** (`prim.hi.defproc_dispatch`) proves the shape holds for 68k-source
  behavior **without any 68k code** (owned behavior SPEC; impl on demand).
- INVARIANTS unchanged: recovery output + byte-identical round-trip UNAFFECTED (DISTILL writes only
  `stdlib/primitives` + docs + `.claude`); golden-neutral; owned-redrawn only (no Apple code copied).
