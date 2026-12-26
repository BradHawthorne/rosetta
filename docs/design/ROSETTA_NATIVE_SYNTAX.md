# Rosetta native assembler syntax: proposal

Status: PROPOSAL. Nothing here is implemented, except the existing switches listed
under "Owner-reserved: Rosetta-native switches that exist today". Every item
marked **OWNER** is a choice reserved for the owner.

## Purpose and boundaries

- asmiigs must first be exact to its three originals: ORCA/M, APW and MPW IIGS
  ([ASM_DIALECTS.md](../reference/ASM_DIALECTS.md)). The native syntax is a
  fourth, opt-in dialect. It never changes the meaning of a file that classifies
  as an original dialect.
- Orchard 6.1 is built by Rosetta. The native syntax is for new Orchard
  assembly. It is backward compatible at the API boundary and adds capability
  only; it does not rewrite shipped Apple sources.
- LLVM-IIGS (another workstream: modern compiled code) is not touched here. The
  native assembler syntax should complement it: Rosetta stays the exact
  assembler and linker for IIGS-native OMF. The overlap questions are listed
  below and in HANDOFF.

## Method

1. Find the floor: the cited semantics of each original dialect, and
   byte-identical output against shipped binaries.
2. Find the ceiling: what the 65816 and OMF allow, such as linker expression
   records and relocation shifts.
3. Design native constructs inside those bounds. Each one states:
   - its idealised shape;
   - its compatibility constraint, which is the exact object code an original
     dialect would produce for the same intent.

## Proposed selection

- A file opts in with a first-line directive, e.g. `_DIALECT ROSETTA`, or with
  `--dialect rosetta:<file>`. It is never inferred, so no original file can
  change meaning.
- **OWNER:** the directive spelling, and whether a project-level default is allowed.

## Proposed operator set

The operator set is unambiguous, with no meaning shared between dialects:

| Construct | Proposal | Rationale |
|---|---|---|
| shifts | `<<` `>>` (logical), `>>>` arithmetic | `|` means different things in ORCA and MPW. Native code should not use it. |
| bitwise | `&` `^` `|`? | **OWNER:** allow `|` as OR (C/MPW-like), or reject `|` in native files entirely. |
| logical | `&&` `||` `!` | C-like. |
| byte select | `#<` `#>` `#^` plus `.lo` `.hi` `.bank` suffix forms | **OWNER:** whether to add the suffix forms. |
| relocatable bitwise | emitted as an OMF EXPR, or a located error | Never a silently wrong constant (see ASM-179 in ASM_DIALECTS.md). |

## Proposed directives, macros and literals (outline)

- **Segments and scoping:** one canonical form, either MPW `PROC/ENDP` or ORCA
  `start/end` with explicit `data`. **OWNER:** which form.
- **Macros:**
  - named parameters, with hygiene for local labels;
  - a C-like conditional `.if/.elif/.else/.endif`, evaluated by the same
    expression evaluator as operands (no separate macro-time evaluator).
  - **OWNER:** whether ORCA `&sym` substitution remains available.
- **Literals:**
  - `$hex`, `%bin`, `0x` and `0b`, with `_` digit separators;
  - character constants with one quoting rule.
  - **OWNER:** whether to accept `0x`/`0b`.
- **Cycle annotations:** an optional `; cycles=` check, verified against the
  65816 timing model. This supports the cycle-exact goal and is opt-in.

## Owner-reserved: Rosetta-native switches that exist today

These three switches are in asmiigs, or were. Each one goes beyond what ORCA/M,
MPW IIGS or APW attest, or is a reporting aid, so each is the owner's call.
They were recorded on 2026-11-18 as **not decided by the agent**. The owner
decided CheckSize the same day (below); `_TOOL` and `--lint` remain open, with
their defaults, CLI options and environment variables unchanged (registry
`platform/include/dialect_flags.h`). The env-gate audit
(the environment-gate audit in the private development repository, class C) points here.

| Switch | Default | What it does | Evidence from the originals | **OWNER** decides |
|---|---|---|---|---|
| `_TOOL` emit: `--tool-emit`, `ROSETTA_TOOL_EMIT` (also on under `--dialect-orca`) | **ON** (registry row `true`; only the literal `0` turns it off) | `_TOOL` is a self-numbering, typed toolbox-call statement. It expands to the same `pea`/`ldx`/`jsl $E10000`/`pla` lines as hand-written source. With the gate off, `_TOOL` is refused. | None. `_TOOL` is a new keyword in no original dialect's namespace, so no ORCA/MPW/APW file can reach it. | Whether `_TOOL` belongs to the native syntax only (selected by `_DIALECT ROSETTA`), stays a global extension, or is dropped; and its default. |
| `--lint`, `ROSETTA_LINT` | OFF | An opt-in reporting pass. It adds a `[lint]` line for code that bypasses the GS/OS FST drivers (direct ProDOS `READ_BLOCK`/`WRITE_BLOCK` through `JSR $BF00`). No emitted byte changes either way. | None. No original assembler has such a pass; this is instrumentation. | Whether it stays as a CLI option (the instrumentation rule would keep it CLI-only and drop the env read), and whether it moves to a separate tool. |
| CheckSize severity (formerly `--checksize-fatal`, `ROSETTA_CHECKSIZE_FATAL`) | **DECIDED 2026-11-18 (owner, 04:39): a located error; the switch is removed (ledger ASM-193)** | asmiigs treats `CheckSize size,limit` as a built-in directive (directive_table.c, directives.c `DIR_CHECKSIZE`). An exceeded check is a located error with a non-zero exit, and no object is written. A check that holds emits nothing. | `CheckSize` is not an assembler directive in MPW 3.0, CPW or ORCA/M 2.0 (none of the three texts lists it). It is an Apple **macro**. A.U.G/Finder/all.macros line 8088 and GS.OS/FSTs/DOS3.3/my.all.macros line 720 define `CheckSize &size,&limit` as `IF &Eval(&size)<=&Eval(&limit) goto .DONE`, then `AError 'Programmer-specified size limit exceeded: ABORT ASSEMBLY!'`; the comment says "This macro causes an assembler error if &size > &limit". MPW 3.0 p. 182: "The AERROR directive generates a synthetic Assembler error". Users in the 6.0.1 tree include GSToolbox/Midi (apple.midi.aii, card6850.midi.aii, midi.equ.aii) and GSToolbox/MIDISynth/ns.equ. | Decided from first principles. CheckSize states an invariant the programmer declared: these bytes must fit a fixed region. If the check fails, the output is wrong, so a warning would let a broken binary through. A source that assembles changes no byte. Apple's own macro makes it an error. Measured before the change: no Apple 6.0.1 source that assembles here exceeds a CheckSize (18 MidiTools/MIDISynth files assemble clean; 6 need MPW AIncludes that are absent: E16.MIDI, E16.Memory). The only source that tripped it was Rosetta's own fixture, which pinned the old warning. The claim that some Apple assertions depend on code the build leaves out was not borne out. No downgrade switch is kept. |

Note: the field comments in apps/asmiigs/include/asmiigs.h (`tool_emit`) and
apps/asmiigs/src/assembler.c (C-TOOL wiring) still say the `_TOOL` gate is
"DEFAULT OFF". The registry row and docs/reference/ENVIRONMENT.md say ON, and
the tests reach the off path only through `ROSETTA_TOOL_EMIT=0`. The comments
are stale; the behaviour is ON.

## LLVM-IIGS overlap questions (for the owner and the LLVM-IIGS workstream)

1. Will LLVM-IIGS emit OMF through Rosetta's linker (linkiigs), or through its own object writer?
2. Should LLVM-IIGS's integrated assembler accept the Rosetta native syntax, or should Rosetta accept LLVM's syntax for inline asm?
3. Who owns the OMF expression and relocation record set? Both tools need EXPR bitwise and shift records.
