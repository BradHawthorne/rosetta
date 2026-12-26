# Rosetta Status

This is the canonical project status document. It reflects the repository state
and test results as of the date in the snapshot below. When this file and the
source tree disagree, re-measure and correct this file — it must not drift.

## Strategic direction

Rosetta is a cross-platform 65816 / Apple IIgs toolchain: an assembler, linker,
C and Pascal compiler front-ends, a disassembler / source-recovery engine
(CIDAR), a resource compiler, disk-image tools, a language server, and a ROM
explorer. Development is organized around a single discipline: keep the toolchain
**mechanically healthy under a deterministic test gate**, and expand validation
coverage outward from that gate.

## What the green gate proves (and what it does not)

The CTest gate proves the **mechanical health of the toolchain** — the tools
build, run, and pass their unit and integration suites, and the compile →
assemble → link pipeline produces working Apple IIgs executables. It does **not**,
by itself, prove behavioral equivalence to any particular external OS or
application corpus. A large 65816 corpus assembling cleanly is a **syntax proof**
— it establishes that the assembler accepts the input, not that the emitted bytes
match a reference. Byte-level and behavioral claims are made separately and only
where an owned golden backs them.

## Snapshot (2026-08-28)

- **Code version:** `3.0.0` (`CMakeLists.txt`, `platform/include/rosetta_version.h`).
  Only `linkiigs` actually reports it; six tools report a stale version and five have no
  `--version` at all (ledger **DOC-03**).
- **Full CTest run:** **252 of 252 passing** (serial, `ctest -C Release`), measured
  2026-08-29 with `GSOS_SRC` and `ORCA_AINCLUDE` set. `byte_diff_ad35driver` reports a
  genuine CTest **Skip** on a clean checkout rather than a failure (**TST-01**); it
  registers on its tracked *reference* but assembles a *source* that is never shipped,
  and `scripts/check_byte_diff.cmake` now exits 77 with `SKIP_RETURN_CODE 77` at the
  three call sites. A bare `return()` was deliberately not used: a zero exit would have
  scored the missing input as a **pass**.
  Qualifications on that number, all measured:
  **(a)** 252 registrations are **249 distinct programs** — root `CMakeLists.txt`
  re-registers several binaries the subdirectories already registered, under a second
  name each. **(b)** The count depends on the machine: a configure resolving Python 3.13
  registers the two romiigs tests, one resolving 3.14 does not. **(c)** Eleven further
  tests sit inside `if(EXISTS …)` wrappers and never register. **(d)** Two of the 252
  report `Skipped`, both `byte_diff_*` gates awaiting a licensed firmware tree; point
  `FIRMWARE_SRC_ROOT` at one and they run.
  **The number is still weak evidence on its own.** A green run says the suite executed
  what it covers, not that a changed area is covered — and seven tests found during the
  2026-08-29 pass were written *from the implementation* and could only ratify it (see
  the `deasmiigs`, `reziigs` and `lspiigs` rows).
- **The `asmiigs_determinism` `-j` flake is fixed.** `check_determinism.cmake` compares full
  SHA-256 and derives a per-invocation temp directory from a hash of the whole invocation;
  `ctest -R determinism -j 12` passes 10/10 concurrently. The stale warning should be
  retired from the documents that still carry it.
- **Toolset:** 13 command-line tools + 4 shared libraries (see the matrix below).
- **Pipeline:** full C / Pascal → `.s` → `.omf` → linked S16 executable, exercised
  end-to-end by the compiler suites (integer, float, and fixed-point programs) **at the
  default `-O0`**. `-O1` and `-O2` currently miscompile universally (**CG-02**).
- **CIDAR:** byte-identical round-trip holds on the **6502 path** — 40 of 40 random
  binaries verified through the documented invocation — and **does not hold on the 65816
  path**, where six independent defects each turn a correct binary into different bytes
  with exit 0 (**DSM-01**). The `--validate` gate that would catch them rejects every OMF
  asmiigs produces and reports the rejection as a skip (**DSM-02**); no CTest exercises it.

> **A full-tree audit on 2026-08-28 produced 192 findings, 50 of them severity-1.** The
> active remediation ledger is
> `internal/AUDIT_2026-08-28_LEDGER.md`, and the
> "Current gaps" column below now cites its IDs. The recurring theme is worth stating here
> rather than only in the ledger: **most of these defects sit where the test suite is
> structurally unable to look** — as of 2026-08-28 the value harness never passed `-O`, no
> test linked a library archive, no test ran `--validate`, there was no Pascal value
> oracle, floating point had no oracle at all (`sim_runner` never enabled the bank-$E1 tool
> trap, so SANE was not emulated), and four CTest drivers could not fail for their stated
> purpose. Every one of those is now open — the harness runs a full `-O2` lane, links an
> archive, drives `--validate`, has Pascal and float lanes, and stands at **175 cases**.
> A green run is still weak evidence about a path nothing drives; the question to ask has
> not changed, only the list of answers.
>
> **Phase 7 extended the audit to the other half of the loop** — `gssquared-fork`, the
> paired emulator — and to the seam between the two trees. It found the same theme one
> level up: the loop is wired but ungated (one CTest reaches the emulator, and it bypasses
> the driver), the verdict it branches on is a *completion* signal rather than a success
> oracle, and the in-tree instruction simulator that backs the C value oracle implements
> 209 of 256 opcodes. Phase 7 also carries the audit's one **retraction**: the coverage
> integration previously recorded here as proven end-to-end round-trips its format but
> currently changes no output.

## Current status matrix

| Area | Implementation | Verification | Current gaps |
|------|----------------|--------------|--------------|
| `asmiigs` | 65816 assembler, 260+ directives, 20 expression functions, 26 first-class extended-ISA mnemonics, STRUCT/INCBIN/INCRES, GLOBAL/INTERSEG/DC-address OMF output, default-ON branch relaxation | Unit + pipeline ctest. Opcode table verified against the WDC map, 256/256; branch relaxation verified convergent and monotone over two randomised soaks | **ASM-01**…**ASM-27** and **ASM-30**…**ASM-32** are closed (2026-08-28/29), each with a registered regression test that fails against the pre-fix build; `asmiigs_fail_loud` alone carries 44 assertions across twelve of them. The two that reshaped behaviour: **ASM-25** — a user macro now overrides a same-named directive, without which `RoutinePtr LONG` in the ORCA stack-frame template defined a relocatable code label instead of a direct-page offset; and **ASM-26** — `SET`/`SETA`/`LCLA` symbols are absolute rather than relocatable. Together those took the Apple GS/OS toolbox corpus from **97/128 to 126/128**. **ASM-30** closed a class the others did not touch: signed overflow in the expression evaluator was **undefined behaviour** — a `-fsanitize=undefined -fsanitize-undefined-trap-on-error` build aborted at **exit 132 with an empty stderr** on `LDA #$7FFFFFFF+1`, and every other build silently substituted the wrapped value. Still open: **ASM-24** (partial) — 227 directive names are unreachable behind the parser whitelist, though the six shadowed aliases are fixed; **ASM-28** (partial) — `&EVAL`, `*`-as-PC and a symbol-table bridge are implemented, but `SETC` holds a *string* and the assembler's symbol table holds numbers, so the two engines cannot share character variables at all — that, not a missing function, is why `FillTo` computes zero and five names stay pinned; **ASM-29** is closed, and the four modules it named led to seven further severity-1 defects (**ASM-33**…**ASM-39**), every one silent. `windmgr.asm`'s 93 rejected `[dp]` operands were not caused by anything in its body: ORCA carries its comment in a free-form fourth field, the parser keeps a tab whose next token is a digit, and the prose word `desktop` in `GrayRgn equ rgnptr2+4<TAB>192 $C0 Handle of desktop region.` matched WindMgr's own `Desktop PROC` — so a direct-page constant classified relocatable, in pass 2 only. The quiet half of the same fold attached relocations to absolute constants, including `size=1` cINTERSEG records on one-byte DP offsets. Pulling that thread: `IF cond GOTO label` was detected and then **discarded**, so ExpressLoad shipped 116 bytes of debug instrumentation (a `sta >Rom_debug+2` ROM write) and the NetBoot console a `Brk` trap on Delete; `AERROR` printed `Error at line N` and exited **0** with the object written; the mac_roman `≥`/`≤`/`≠` glyphs and ORCA's `//` modulo were unrecognised, so the evaluator stopped at the operator and answered from the left operand alone; and four macro-engine defects made the `hex` macro every GS/OS pixel map uses emit a 28-character row as **one byte** — or, once the comment above its loop was parsed as a second `WHILE`, as nothing at all. The toolbox corpus is **127/128 with the ratchet at zero**, and both corpus gates now compare the output hashes they had always recorded. Still open: **ASM-40** — the bare and qualified spellings of a Record Export member disagree (6 vs $14), which the fixture could not see because its own `aerror` assertions had never been evaluated. |
| `linkiigs` | Multi-segment linking, stable OMF output; `--verify`; incremental mode; **library archives work** (fixed 2026-08-29) | `linkiigs_library_archive` links an archive end to end and runs the pulled member in the simulator; `linkiigs_damaged_input`, `linkiigs_org_relocation` and `linkiigs_org_below_base` cover the rest | **LNK-01**…**LNK-10** are all closed. The last four (2026-08-29): **LNK-07** a symbol defined by two objects is an error rather than first-wins-and-be-quiet; **LNK-08** all five relocation readers bounds-check the patch site, and a truncated relocation set is refused rather than re-emitted; **LNK-09** `--load-file` and five environment gates are in the incremental-cache signature; **LNK-10** the raw-data fallback is loud, and the writer checks every `fwrite` and the `fclose` — which mattered only after fixing that `liblink_omf_file_write` returns `bool` into a `< 0` test, so the failure branch was unreachable. `--super-interseg`, `--wide-reloc`, `--honor-org` and `--eval-expr` each still print "not yet implemented". |
| `deasmiigs` (CIDAR) | Multi-pass recovery pipeline with quality reports, BLOAD/memory xref | ctest + regression; 6502 round-trip verified on 40/40 random binaries. `deasmiigs_validate_gate` drives `--validate`; `deasmiigs_deep_flow`, `deasmiigs_label_uniqueness` and `deasmiigs_dproj_roundtrip` cover the rest | **DSM-01**…**DSM-09**, **DSM-11**…**DSM-18** and **DSM-20**…**DSM-22** are closed or materially advanced. The 2026-08-29 pass: **DSM-12** — both call tables are generated from `data/sigdb.tsv` and now agree with it exactly (0 of 1275 toolbox entries and 0 of 54 GS/OS calls disagree, from 331 of 408 and 27 of 43); recovered source called `$7904` `DrawString` when it is `FrameRgn`. **DSM-15** — `$C006/$C007` and `$C05E/$C05F` were inverted and two state fields unreachable; the tests *required* the wrong SHR answer. **DSM-07** — four ways naming corrupted the bytes, all now round-tripping byte-identically. **DSM-08/20/21** — the stack-balance report was unreachable, then inverted on all three fixture shapes, then attributed to the wrong function; each defect hid the next. **DSM-13/14** — 41 corrupted equate names and 32 name collisions between two Monitor tables. Still open: **DSM-09** and **DSM-10** in part — liveness has no CFG, `dataflow`'s kill set is incomplete, `detect_dead_code` runs before jump tables resolve — plus the `--project FILE` write-back half of **DSM-19**. |
| `cciigs` | C89/C99/C11/C23 front-end → libcg → asmiigs → linkiigs; C stdlib + math builtins; C→toolbox lowering (typed toolglue via sigdb) | ~203 e2e + unit tests; the adversarial value cases run **twice, at `-O0` and `-O2`** (TST-05), plus `cciigs_limits_and_preprocess` for the `-E`, capacity and `#if` paths | **CC-01**, **CC-02** and **CC-04**…**CC-08** are closed. **CC-08** is new and was found while verifying CC-05: two consecutive `#if 1 … #else … #endif` blocks compiled the **else** arm of the second, because `pp_is_active()` scans `0..cond_depth` inclusive and the `#if` handler asked it *after* incrementing — inspecting the previous sibling's stale state. Pre-existing, silent, and reproducible in the pre-session binary. **CC-04**: libcg mangles identifiers over 63 characters to a bounded unique form, so a 70-character C name compiles instead of being refused. **CC-07**: the peephole buffer grows instead of discarding a long function's tail, and `CG_MAX_EXTERNS` rose from 256 to 4096 — the shipped `iigs/tbox.h` declares **1275** prototypes, so it had been overflowing by five times and silently dropping extern declarations. **CC-03** remains partial: float value-correctness is unverifiable here because the simulator stubs bank $E1. |
| `pciigs` | ISO 7185 Pascal + ORCA-compatible extensions; string/memory/utility builtins; file I/O; unit/module system (`.sym`) | 201 e2e cases assert that compilation and assembly succeed, and since 2026-08-29 a **Pascal value lane** in `tools/value_harness.py` (**TST-06**) links the real `rt.o` and asserts values in the simulator — which is what turned PC-01…PC-16 from readings into measurements. `pciigs_sane_abi` asserts the emitted assembly for the SANE built-ins, because the simulator stubs bank $E1 | **PC-01**…**PC-09** and **PC-11**…**PC-17** are closed. **PC-14**: assignment is type-checked at all — `pc_type_compatible` returned true for any two types of the same kind and nothing called it, so `s := i` block-moved 11 bytes from the *value* of `i` treated as an address. **PC-17**: `parse_type_decl` resolved a named type by copying into a placeholder, leaving one declared type as two `pc_type_t` objects; with that closed, enums and records are nominal again per ISO 7185 6.4.5. **PC-10** remains open for its real subject — one shared `~RETBUF` aliases nested record returns, which needs the hidden-result-pointer convention — though the oversize case, which returned a pointer into a frame `PC_RET` had just reclaimed, is now a diagnosed limit. |
| `libcg` | Shared code generator: p-code IR → 6-pass optimizer → 65816 gen → native peephole | Unit tests + compiler e2e at **both `-O0` and `-O2`** — `tools/value_harness.py` builds an O2 lane from every C case and requires identical values (**TST-05**) | **CG-01** and **CG-02** are closed, and `tools/value_harness.py` now runs every C case a second time at `-O2` (**TST-05**), so the optimizer stack is exercised rather than merely reachable. The Pascal lane runs at the default level only — pciigs shares libcg, so the optimizer itself is covered; what is not is Pascal-specific p-code reaching it. |
| `reziigs` | Rez resource compiler with a typed-template fieldspec encoder (byte-exact on fixed-layout chrome types) | `test_encoder` 15/15 | **REZ-01**'s mechanism is fixed: a template that parses but contains a construct the encoder cannot emit used to fall through *silently* to a raw heuristic, so a `.r` file using any unsupported feature produced a plausible-looking resource fork that was wrong, with rc 0. It now fails the compile and names the construct. Two tests *required* that fallback and asserted its bytes; both are rewritten. Still open: `cstring`/`string`/`wstring` are refused rather than implemented, embedded NULs truncate, `#ifdef/#else` drops both branches, digit separators truncate, and FourCC types truncate to 16 bits — and a template declared for a FourCC type is never attached, so the new refusal cannot fire for one. |
| `libdisk` / `diskiigs` | 2IMG/PO/SmartPort/NuFX surface, full WOZ 1.0/2.0 read/write | ctest + regression. Container round-trips verified byte-identical; WOZ CRC enforced; ShrinkIt decompression genuine and CRC-verified. `test_libdisk_name_and_lock` and the extended `test_libdisk_sapling_oob` now drive `add`/`rename`/delete and the 2IMG lock through the library API | **DSK-01**…**DSK-07** are closed. **DSK-05**: the sapling/tree walks on the DELETE path are clamped to the 256 pointers an index block can hold — the read path had that guard and the delete path never got it, so a crafted EOF walked ~32 KB past a stack buffer. **DSK-06**: ProDOS names are validated at creation and the ProDOS extract callback sanitises, as the DOS 3.3 and 3.2 callbacks already did. **DSK-07**: the 2IMG LOCKED bit is honoured, and a foreign image whose reserved `$3C..$3F` bytes are not this tool's CRC now **warns and loads** instead of being refused — that refusal was an interoperability failure caused by our own non-standard extension. Still open: **DSK-08**, **DSK-09**. |
| `lspiigs` | Diagnostics, completion, hover, symbols, formatting, semantic tokens | C tests + integration — but both harnesses are **structurally blind** to the transport: the integration test splits on `\n` and strips `\r`, and the transport test compares against a `tmpfile()` rather than stdout (**TST-07**). `lsp_malformed_framing` (added 2026-08-29) is not blind: it sends each malformed message FIRST and a well-formed `initialize` SECOND, and asserts the second is answered | **LSP-01**…**LSP-03** are closed, **LSP-04** in its framing half, and **LSP-05** in its position half. Positions convert through UTF-16 — the spec-correct column now resolves and the byte column no longer does — and two separate tokenizers that both stopped at the first non-ASCII byte (raising `Undefined symbol 'CAF'` on a valid `LDA CAFÉ`) now accept UTF-8. Three hard-coded `"character": 100` range ends carry the symbol's real length. **LSP-04 and LSP-05 are now closed but for one item.** 2026-08-29: `hover` printed `Value: $0000 (0)` for EVERY equate (a hard-coded zero stored at definition time and printed as fact); `didClose` never published an empty diagnostics array, so errors from a closed file stayed on screen for the session; `LSPIIGS_SYNC` was read and then overwritten by the client, so the override could not override; `completion` did `(void)params;` and could never offer a name the programmer had written; and the line index threw away each line's terminator, so formatting a CRLF file — a whole-document edit — rewrote every line ending in it. Still open: included symbols are never followed, so every file using `stdlib/include/*.equ` is blanketed with "Undefined symbol" hints. |
| `dumpiigs` / `fesextract` | Record-level OMF dumper; GS/OS front-end-surface extractor + contract linter | ctest (`fes_selftest`, which is a genuine assertion suite, not a stub); 594 fuzz runs produced no crash | **DMP-01** and **L65-02** are closed. The dumper could not read its own toolchain's objects — 104 of 1375 aborted, 100% on `$EB` — from an operand table that disagreed with lib65816's evaluator on four opcodes and an inability to decode the house extern-ref framing `asmiigs` writes; 0 of 282 abort now. All three OMF readers agree with each other **and with `omf_records.c`, the encoder that writes the records**, on `$E7`/`$E8`/`$F0`. **TST-07**: `--histogram` never called `expr_walk`, so the blessed baseline reported aborted=false rc=0 on the same bytes that gave rc=1 in text and JSON. |
| Owned interfaces (`interfaces/owned/`, `data/sigdb.tsv`) | Re-authored ORCA E16/M16 equates + cciigs toolbox headers generated from an owned signature database (`gen_tbox.py`, `verify_sigdb.py`) — call numbers/ABI are facts, re-authored not copied | `verify_sigdb`; the macro-vs-sigdb call-number cross-check | Struct-width resolver + Rez/Pascal emitter arms are broadening phases |
| `romiigs` | PySide6 ROM explorer (~74,500 Python LOC): component-aware navigation (ROM 01/03/04/ROM5), 65816-aware disassembly, region classification, AI-assisted annotation, ROM diff | ~1,260 pytest functions | Not yet exercised by outside users |
| `lib65816` simulator | 65816 instruction simulator; backs `sim_runner`, the C value harness, and `asmiigs` unit tests | Cross-checked this pass against a second, independently-written 65816 core: **103 identical instruction sequences, 60 agree exactly, 28 disagree on architectural state, 15 more on cycles**. The harness exists and runs. **SIM-10** (2026-08-29): `sim_runner` never set `trap_bank_e1`, so no bank-$E1 tool call was ever intercepted — the TextTools/Memory-Manager stubs never ran and SANE was not emulated, which is why two severity-1 float entries (RT-01, CC-03) could not be closed. An FP816/ELEMS816 model now executes the runtime's float routines, and the harness gained twelve value cases across C `float` and Pascal `real` | **SIM-01** implements **209 of 256 opcodes** — `LDA dp,X` and `STA dp,X` among the 47 missing, so a common instruction stops the simulator; **SIM-02** `XCE` into emulation sets only `E`, leaving 16-bit A/X in “emulation mode” — the mode every Apple II binary runs in; **SIM-03** the emulation-mode stack does not wrap within a multi-byte access, so `JSR`/`RTS` at `S=$0100` returns to the wrong address; **SIM-04** `TAX`/`TAY`/`TXA`/`TYA`/`TXS` ignore the M/X width flags; **SIM-05** `RTI` skips index truncation and decimal `ADC`/`SBC` leaves V stale; **SIM-06** no width, page-cross or direct-page cycle penalties — ten probes, every one low. **This is the oracle nearest to hand and the least trustworthy instrument in either tree** |
| Closed loop (`gssquared-fork`) | `GssquaredDriver` boots a linked artefact headless and parses a `GSDIAG:` verdict; `CtrlSession` drives the 62-verb CTRL rail; `A2COV1` coverage flows emulator → `deasmiigs --coverage` | **Three registered emulator-backed gates**: `gssquared_boot_behavioral` (golden SHR hash + progress + toolbox-error budget, three verified negative controls), `ctrl_session` (writes guest RAM, reads it back, requires a wrong assertion to FAIL), `rt_fixed_fmul_value`. `ROSETTA_REQUIRE_GSSQUARED=1` makes every skip fatal on the oracle machine | All 21 Phase 7 `INT` items closed 2026-08-28. Remaining in that phase: **SIM-01**…**SIM-06** (the in-tree simulator implements 209 of 256 opcodes and is the backend of the only C value oracle) and the `GSQ` items, which belong to the paired repository — notably **GSQ-04**/**GSQ-05** (coverage producer marks bytes never executed; runtime vs static addresses) and **GSQ-19**/**GSQ-20** (two one-line fixes that remove both confirmed nondeterminism sources) |
| Documentation | Reference corpus + canonical docs; under an accuracy/currency walk | This file + per-area docs | Walk in progress (task #82) |

## Compilation pipeline

```
  Source (.c / .pas)
       │
       ▼
  ┌──────────┐     cciigs or pciigs
  │ Compiler │     (front-end → libcg → assembly text)
  └────┬─────┘
       │  .s file (+ .sym for Pascal units)
       ▼
  ┌──────────┐     asmiigs
  │Assembler │     (MPW/ORCA-M syntax → OMF object)
  └────┬─────┘
       │  .omf file
       ▼
  ┌──────────┐     linkiigs
  │  Linker  │     (crt0.omf + user.omf + unit.omf + rt.omf → executable)
  └────┬─────┘
       │  S16 executable
       ▼
  Apple IIgs (or emulator via runiigs)
```

### Pascal separate compilation

```
  unit.pas ──► pciigs ──► unit.s + unit.sym
                              │
  program.pas ──► pciigs ─────┤ (reads unit.sym, emits EXTERN/INTERSEG)
                   │          │
                   ▼          ▼
              program.s    unit.s ──► asmiigs ──► *.omf ──┐
                   │                                       │
                   └──► asmiigs ──► program.omf ──► linkiigs ──► executable.omf
```

## Runtime library (`stdlib/runtime/`)

| Module | Lines | Contents |
|--------|-------|----------|
| `rt.s` | ~5,620 | 16/32/64-bit arithmetic; Pascal I/O (console + file via `~IOFile` routing); memory (NEW/DISPOSE/HALT); strings (`~SCMP`, `~CONCAT`, `~COPY`, `~POS`, `~INSERT`, `~DELETE`); sets (UNION/INTER/DIFF/EQ/IN); file I/O (`~ASSIGN`/`RESET`/`REWRITE`/`CLOSE`/`FEOF`/`FEOLN`/`IORESULT` via GS/OS); SANE float ops (80-bit Extended dispatched to the FP816 toolset); utilities |
| `crt0.s` | ~79 | Native mode (CLC/XCE, REP #$30), TextStartUp, SANEStartUp, `JSL main`, SANEShutDown, GS/OS QuitGS |
| `rt_fixed.s` | ~1,453 | 16.16 signed fixed-point runtime — a drop-in replacement (`-ffixed`) for the SANE float routines, sharing their symbol names (`~FADD`, `~FMUL`, …) and including transcendentals (`~Sin`, `~Cos`, `~Sqrt`, `~Exp`, `~Ln`, `~Arctan`); self-contained, no SANE-tool dependency |

Built by CMake (`add_custom_command`) into `build/stdlib/rt.omf`, `crt0.omf`, and
the fixed-point variant. The linker pulls the appropriate runtime into each
executable.

## CIDAR source-recovery status

Active:
- Multi-pass recovery (CFG, patterns, naming, equates, typed data, output enrichment)
- Round-trip workflows, OMF inspection/comparison, analysis export
- Regression automation (`apps/deasmiigs/tests/test_cidar_regression.py`)
- Validated on 10 real Apple II binaries, all 5/5
- BLOAD cross-reference (`--bload-report`, `--memory-xref`) and inline string
  auto-detection for DOS file operations

Gaps:
- Regression relies on synthetic fixtures more than real-title corpora
- Heuristic relocation-target discovery skips some relocation sizes in one path

## `diskiigs` / `libdisk` status

Active: 2IMG/PO creation + conversion; SmartPort info/extract/build/verify;
NIB/WOZ/SHK utilities; malformed-input fuzz checks; full WOZ 1.0/2.0 read/write.
WOZ header validation checks signature/version framing and CRC consistency
(`woz_crc_valid`, with a `--force-crc-mismatch` override for salvage).

## Hardening history

The toolchain went through an extended adversarial hardening campaign (100+ bugs
found and fixed across all components: linker guards, heap/overflow bounds,
codegen and peephole correctness, Pascal set/string/parameter handling, the
runtime calling convention, and CIDAR quality). That work is complete and folded
into the current suites; `docs/DEBUGGING_HARDENING_STATUS.md` retains the
per-iteration detail. New defects are tracked in the maintainer remediation notes in the private
development repository and cleared against the 126-test gate.

## Canonical source of truth

For current status, treat this file as authoritative. Historical planning and
archival documents remain useful for context but can contain superseded
assumptions.
