# Environment variable reference

**Status:** written 2026-08-28 from a source sweep of the working tree. Every read site
below was located by `grep`; entries marked *proven* were demonstrated by running the
tool. Tracked as **DOC-04** in
`../internal/AUDIT_2026-08-28_LEDGER.md`.

## Why this document exists

Roughly seventy environment variables change how the Rosetta tools behave, and until the
2026-08-28 sweep about thirty-three of them were documented nowhere. A second sweep on
2026-08-29 found five more that the first had missed -- four of them **byte-affecting** --
and added eleven introduced by the ledger remediation; both groups are in their own
registry section below. `asmiigs --help` mentions **no**
environment variable at all.

That matters more here than it would in most projects, because Rosetta's central claim is
byte-identical reproduction. If the emitted bytes depend on ambient state, then two builds
of the same source can differ between CI and a developer shell, and **nothing in the
artefact records which dialect produced it**. A byte-diff gate cannot distinguish "the
assembler changed" from "someone had a variable set".

This is not hypothetical. Assembling a real GS/OS source
(`GSFirmware/AD3.5Driver/AD35driver.aii`) produces different bytes under
`ROSETTA_MPW_RECORDS=1` (removed 2026-11-18, ledger ASM-189), and once produced one seven bytes
smaller under `ROSETTA_ATLOCAL_RELOC=0` (no longer reproducible on 2026-11-18; removed with ledger
ASM-190). Both were measured; neither appeared in any help text.  (A third, `ROSETTA_ATLOCAL_NUM`, was
removed once forward `@N` references were resolved by rule instead of by switch.)

`docs/SHARED_FOUNDATION.md` already anticipates this in two of its standing rules — rule 2
("do not bake product layout into the toolchain") and rule 6 ("new flags or modes earn
their place as documented general capability, or stay explicitly opt-in"). The variables
below are the outstanding debt against those rules.

## How the gates work — three mechanisms, two default polarities

Rosetta reads environment variables through three separate mechanisms. A reader who learns
one and assumes it generalises will be wrong, so all three are described here.

### 1. The value-gate idiom

The convention exists because of a real bug. `getenv()` returns non-NULL for `FLAG=0` and
for `FLAG=` (empty), so the naive `if (getenv("FLAG"))` test **enables** a feature that
the user explicitly set to zero — the trap that, per the comment at
`platform/include/dialect_flags.h:15-20`, once silently ran branch relaxation ON. Every
gate therefore tests the *value*:

```c
const char *v = getenv(env_name);
bool on = v && v[0] && strcmp(v, "0") != 0;      /* absence, "" and "0" all mean OFF */
```

### 2. The central registry — `platform/include/dialect_flags.h`

Sixteen flags declare themselves in one table (`dialect_flags_table[]`, `:177-194`), each
with a CLI spelling, an environment variable and a `default_on` boolean. A flag turns on
via `--flag` **or** a truthy environment variable.

**The header's own summary is wrong, and asymmetrically so.** `:6-8` states "Every flag
here is DEFAULT-OFF and INERT". Two flags are `default_on = true` (ledger LNK-67
removed the third, `FLAG_EVAL_EXPR`):

| Flag | Variable | Default |
|---|---|---|
| `FLAG_STRICT_EMIT` | `ROSETTA_STRICT_EMIT` | **ON** |
| `FLAG_TOOL_EMIT` | `ROSETTA_TOOL_EMIT` | **ON** |

For those two the gate takes the inverse branch: only the literal `"0"` disables them.
So `ROSETTA_STRICT_EMIT=""` leaves that flag **on**, while `ROSETTA_LINT=""` turns its flag
**off** — from assignments that look identical. There is also no way to disable a
default-ON flag from the command line, because `dialect_flags_set()` can only set `true`;
there is no `--no-<flag>` spelling, so the environment variable is the only control.

`FLAG_EVAL_EXPR` was the third. Its `=0` skipped the linker's expression apply pass and
left placeholder zeros, including in Rosetta's own cross-segment BRL (a RELEXPR); ledger
**LNK-67** removed the variable and refuses `--eval-expr`. Expression records are always
evaluated.

### 3. Local gates in `apps/asmiigs/src/codegen.c`

codegen defines its own helper rather than pulling in the registry, and it inverts the
default:

- `dialect_flag_env_off_gate(name)` — **default ON**, off only for an explicit `=0`.

Its default-OFF twin, `dialect_flag_env_on_gate`, was removed with ledger **ASM-94** along
with the last two variables that used it.

The comment above the helper gives the rationale, and it is a good one: these are behaviours
"that turned out to be simply correct, where default-OFF was preserving bug-compatibility
with earlier asmiigs output rather than compatibility with the real target binaries." In
other words, the default-ON set is a list of fixes, each retaining an escape hatch back to
the old wrong behaviour for archaeology.

Ledger **ASM-184** removed ten of the twelve default-ON variables this section listed, with
sixteen other default-ON switches (see *Removed by ledger ASM-184* below): each restored
a known-wrong output. `ROSETTA_UNDERSCORE_ENDS_SCOPE` still uses it (`ROSETTA_EXTERN_RELOC_FIX`
and `ROSETTA_ATLOCAL_RELOC` were removed with ledger **ASM-190**). None uses a default-OFF gate any more:
`ROSETTA_PROC_SCOPE` and `ROSETTA_PROC_LOCAL_REF_ABS` were removed with ledger **ASM-94**
(the cases they were written for assemble correctly by default, and neither changed any
corpus object), and `ROSETTA_HONOR_ORG` with ledger **LNK-19**.

**Setting a remaining default-ON variable to `0` can change emitted bytes.** The AD35driver
measurement once quoted here (`ROSETTA_ATLOCAL_RELOC=0`, 12,219 against 12,226 bytes) did not
reproduce on 2026-11-18: the source assembles to one 10,361-byte object at unset, `0` and `1`.

## Classification

| Class | Meaning |
|---|---|
| **BYTES** | Can change emitted output bytes |
| **POLICY** | Changes error, warning or exit behaviour without changing bytes on success |
| **PATH** | Locates an input, tool or corpus |
| **DIAG** | Tracing or debug output only |
| **BUILD** | Affects reproducibility metadata |
| **SYSTEM** | Read but not owned by Rosetta |

## Registry — BYTES

These change what the tools emit. Treat any of them appearing in a build environment as a
material fact about the artefact.

| Variable | Tool | Read site | Default | Effect |
|---|---|---|---|---|
| `ROSETTA_DC_A_ADDR` | asmiigs | `dir_data.c` | — | **No-op since 2026-08-31 (ledger ASM-57).** `DC.A`/`DA` now always emit ORCA/M's 3-byte address, which is what Apple's own source specifies (`sp_blknum dc.a 0 ; Block number (3 bytes)`). Kept accepted so scripts that set it keep working. |
| `ROSETTA_HDR_XSEG` | linkiigs | `linker.c` | OFF | Declaration-order segment layout (linkiigs). asmiigs no longer reads it: its cross-segment single-base `DC.W` interseg became unreachable once ASM-60's record is unconditional (ASM-184). Its extern-difference half and the linker fold that read the field as an addend were removed by ASM-71; a difference with an import is an expression by default. `ROSETTA_SYMDIFF_XSEG` was removed with it. |
| `ASM_RELAX_LIMIT` | asmiigs | `codegen.c` | — | Iteration cap on relaxation. |
| `ROSETTA_TOOL_EMIT` | lib65816 | registry | **ON** | `_TOOL` self-numbering typed toolbox-call emit. |
| `ROSETTA_DIALECT_ORCA` | asmiigs | registry | OFF | Master switch selecting the ORCA binding for collision tokens. |
| `ROSETTA_EQU_REDEF` | lib65816 | `symbols.c` | — | `EQU` redefinition policy; affects which value a duplicate symbol keeps, so it can change bytes. |

### Removed by ledger ASM-184

Each of these was a default-ON fix whose `=0` restored an earlier, wrong output
(the environment-gate audit in the private development repository, class A, measured against the three corpus
scopes). The reads and the off paths are gone; setting any of them changes nothing, which
the `asmiigs_env_gates_removed_*` tests check over the whole corpus.

| Variable | What `=0` used to restore |
|---|---|
| `ASM_BRANCH_NARROW` | an environment override of the relax pass (`--no-relax-branches` remains the CLI choice) |
| `ASM_LAYOUT_SETTLE` | no settle re-walk: forward-referenced small `EQU`s put later addresses out of phase (ASM-31) |
| `ASM_RELAX_LOCALS` | no `@`-local branch tightening |
| `ROSETTA_BRANCH_SHRINK_FWD` | a +125..+127 forward branch left long |
| `ROSETTA_DCB_LONGEXPR` | the 31-character `DCB` count truncation (ASM-41) |
| `ROSETTA_DCW_LABEL_RELOC` | `DC.W label±const` with no relocation (ASM-60) |
| `ROSETTA_DL_RELOC_EXPR` | `DC.L`/`ADR label±const` with no relocation (ASM-60) |
| `ROSETTA_ENTRY_PROC_ALIAS` | no per-PROC alias for an entried label reused as a local (SIG-019) |
| `ROSETTA_EQU_PROC_ALIAS` | no per-PROC alias for a PROC-local `EQU` (SIG-019) |
| `ROSETTA_EXTERN_ADDEND` | `>import+const` without its extern reference (SIG-024) |
| `ROSETTA_LOCAL_PROC_SCOPE` | `_`/`.` locals scoped per segment, not per PROC (SIG-009) |
| `ROSETTA_LONGA_WINS` | REP/SEP/XCE tracking into immediate width (ASM-86) |
| `ROSETTA_MACRO_LAB_DEFER` | a macro call's label pre-defined at the call PC (ASM-83) |
| `ROSETTA_MACRO_REENTRANT` | the truncating nested-macro path (ASM-85) |
| `ROSETTA_NOT_C5` | high-ASCII `$C5` and UTF-8 `≈` read as part of a name |
| `ROSETTA_ORG_SKIP_GUARD` | an `org X,skip` guard relocating a labelled empty segment (ASM-87) |
| `ROSETTA_PLAIN_PROC_ALIAS` | plain PROC-local labels bound to the first definition in the segment |
| `ROSETTA_PROC_LOCAL_REF` | forced/`jsl` references bound to the first definition (SIG-005) |
| `ROSETTA_RECORD_EQU_QUALIFY` | no `record.label` for an `EQU` inside a `RECORD` |
| `ROSETTA_RECORD_SEGMENTS` | MPW data records left in the current segment (ASM-161) |
| `ROSETTA_SEG_RESUME` | re-entering a `SEG` restarting at 0 (ASM-93) |
| `ROSETTA_STRING_PASCAL_DC` | `STRING PASCAL/GS/C` ignored by `DC.B`/`DCB` strings |
| `ROSETTA_TEMPORG_REVERT` | a `tempOrg` PC leaking past `ENDP` (GSOS61-40) |
| `ROSETTA_WIDE_RELOC` | truncating an offset that does not fit the compact record (ASM-61); asmiigs no longer reads it, the registry row stays |
| `ROSETTA_WORD_OPS` | bare `AND`/`OR`/`EOR`/`XOR` not recognized |
| `ROSETTA_WORD_OP_MOD` | bare `MOD` not recognized (SIG-030) |

### Removed by ledger ASM-190

Class C of the audit: none of these changed any corpus object at `0` or `1`, and a probe
written to reach each read site changed nothing either (the environment-gate audit in the private development repository,
"Reach check, 2026-11-18"). The reads are gone; for a default-ON one the ON behaviour is the
only one. The `asmiigs_env_gates_removed_*` tests check that the asmiigs binary no longer carries any of
these names.

| Variable | What it was |
|---|---|
| `ASM_EXPR_STRICT` | a second diagnostic for a data operand ASM-183 already rejects |
| `ROSETTA_ASSUME_TRACKING`, `ROSETTA_EXPRESS_RELOCS`, `ROSETTA_EXPRESS_BYTE_EXACT`, `ROSETTA_HONOR_ORG` | registry rows nothing read; `--assume-tracking`, `--express-relocs`, `--express-byte-exact`, `--honor-org` and `--asm-branch-narrow` are now unknown options to asmiigs and linkiigs |
| `ROSETTA_SCOPE2`, `ROSETTA_SCOPE2_TRAMPOLINE` | the S-SCOPE scope tree and its promotion of an unresolved `@`-local to a global; `--scope2` is an unknown option |
| `ROSETTA_MACRO_S2I` | `&s2i(...)`, which the macro substitution pass already evaluates unconditionally |
| `ROSETTA_ENDF_NOBYTE` | a one-byte PC advance in the `DIR_ENDF` case, which no spelling reaches (`ENDF` is `DIR_ENDP`) |
| `ROSETTA_ATLOCAL_RELOC`, `ROSETTA_EXTERN_RELOC_FIX`, `ROSETTA_DOTTED_RELOC_ORG` (default ON) | `=0` paths that changed nothing; the ON behaviour stays |
| `ROSETTA_RELOC_SHIFT8`, `ROSETTA_RELOC_ORG_OFFSET` | branches of the leading-symbol scan that the relocatable-term fold after it overrides |
| `ROSETTA_RELOC_AUDIT` | a diagnostic whose only reports came from the removed paths |



### Removed in class B (ledger ASM-185 to ASM-189, L65-18)

Default OFF; `=1` changed the corpus bytes (the environment-gate audit in the private development repository, class B).
Setting any of them now changes nothing, which the `asmiigs_env_gates_removed_*` tests check over the whole
corpus.

| Variable | What `=1` did | Now |
|---|---|---|
| `ROSETTA_SYMDIFF_RELOC` | a two-label EXPR for a same-segment `DC.W end-start` (29 modules) | the folded constant only; the record cannot change a linked byte, and no Apple object shows it (ASM-185) |
| `ROSETTA_EXPORT_RECORD_MEMBERS` | exported RECORD/DSECT template members as OMF globals (36) | members stay private (ASM-09, ASM-186) |
| `ROSETTA_SUPER_INTERSEG` | SUPER (`$F7`) interseg compaction (31) | the CLI option `--super-interseg` only (ASM-187); inert in linkiigs |
| `ROSETTA_OMF_LEGACY_EXPR_POS` | the house `$EB` extern record (36 moved, 18 failed) | conformant positional records only; readers accept both (L65-18) |
| `ROSETTA_OMF_LEGACY_SYM` | the house `$E6` GLOBAL with a value field (36) | conformant GLOBAL/GEQU only; readers accept both (L65-18) |
| `ROSETTA_NO_MACRO_OVERRIDE` | no macro replaced a directive (36 moved, 13 failed) | the file's dialect decides: MPW lets a macro replace a directive, ORCA/M never replaces one of its own 70 directives (ORCA/M 2.0 p. 334; ASM-188) |
| `ROSETTA_MPW_RECORDS` | `=0`: operandless RECORD as a template (16 moved); `=1`: weak field equates (3 moved, 6 failed) | an operandless RECORD is always MPW storage, and RECORD is MPW only (MPW 3.0 Assembler Reference pp. 64, 76; ASM-189) |
| `ROSETTA_MACRO_OVERRIDE_ALL` | nothing since ASM-28 emptied the list it bypassed | read by nothing; listed so a script that sets it is not misread |

## Registry — POLICY

| Variable | Tool | Read site | Default | Effect |
|---|---|---|---|---|
| `LINK_ALLOW_UNRESOLVED` | linkiigs | `linker.c:2879`, `:2934`, `:4148` | OFF | Downgrades unresolved externals **and** dropped INTERSEG relocations from errors to warnings, and forces partial output. See below. |
| `ROSETTA_STRICT_EMIT` | lib65816 | `omf_records.c` | **ON** | Fail loudly on otherwise silent-lossy emit paths. |
| `ROSETTA_LINT` | asmiigs | registry | OFF | Opt-in MLI→GS/OS migration lint. |

## Registry — PATH, DIAG, BUILD, SYSTEM

| Variable | Class | Tool | Read site | Purpose |
|---|---|---|---|---|
| `ROSETTA_HOME` | PATH | rosetta-cli, runiigs | `main.c` | Locates the installation root. **Currently the only working way to make `rosetta new` find its templates**, and it appears in no `.md` file — ledger **CLI-01**. |
| `ROSETTA_EMULATOR` | PATH | runiigs | `main.c` | Emulator executable. Documented in `docs/REFERENCE.md`. |
| `ROSETTA_REQUIRE_GSSQUARED` | POLICY | scripts | `differential/fixed_value_harness.py` | Set to `1` to turn every graceful skip into a **failure**. The default (unset) keeps the skip, so a partial build is never blocked — but that also meant the only genuine closed-loop gate contributed nothing to the suite's pass count and nobody could tell. Set it on the one machine that has the emulator. Ledger **INT-20**. |
| `ROSETTA_EMULATOR_GSSQUARED` | PATH | scripts | `differential/emulator.py` | Overrides the auto-detected gssquared path. A path that does not exist is a **hard error** (`EmulatorConfigError`), not a silent fallback — a typo used to re-select one specific machine's binary while the harness still reported PASS. Unset it to auto-detect. Fixed 2026-08-28, ledger **INT-16**. |
| `A2GSPU_UCRT_BIN` | PATH | scripts | `differential/emulator.py` | Directory holding the MSYS2 UCRT64 DLLs. Prepended to the child's `PATH`. **Without these DLLs the emulator exits `0xC0000135` with no useful message** — the most likely first-run failure on a fresh Windows box. |
| `MSYS2_ROOT` | PATH | scripts | `differential/emulator.py` | Fallback root used to derive the UCRT64 bin directory when `A2GSPU_UCRT_BIN` is unset. Last resort is the hard-coded `C:/msys64/ucrt64/bin`. |
| `RUNIIGS_BOOT_IMAGE` | PATH | runiigs | `main.c` | Fallback boot image. Documented. A bad value is silently ignored — only `--boot` names the offending path. |
| `ROSETTA_CORPUS_DIR` | PATH | liblink tests | `test_omf_conformance.c` | Private OMF-conformance corpus. |
| `GSOS_SRC` | PATH | asmiigs tests | `gsos_corpus.py` | Private GS/OS source tree. Exits 2 when unset, so the gate never passes vacuously. |
| `ORCA_AINCLUDE` | PATH | asmiigs tests | `gsos_corpus.py` | ORCA include tree for the same corpus. |
| `GSOS_CORPUS_SCOPE` | PATH | asmiigs tests | `gsos_corpus.py` | Selects a corpus subset. |
| `PATH`, `PATHEXT` | SYSTEM | rosetta-cli, runiigs | `main.c` | Tool lookup. |
| `TMP`, `TEMP` | SYSTEM | deasmiigs, tests | `validate.c`, test files | Scratch location. `--validate` keys its temporary files on the input **basename** only, so concurrent runs on same-named inputs collide. |
| `SOURCE_DATE_EPOCH` | BUILD | libdisk | `disk.c` | Reproducible-builds convention: fixes the timestamp written into a created image so the output is deterministic. Undocumented until now; worth pinning in CI. |
| `LSPIIGS_SYNC` | — | lspiigs | `handlers/initialize.c:9-19` | Intended to force full or incremental sync. **It cannot**: the environment value is read first and then overwritten by the client's capability, so it never takes effect. Documented in `docs/REFERENCE.md` as able to "force" a mode, which is wrong. |
| `ROSETTA_INGEST_REPORT` | DIAG | asmiigs | registry | Writes the per-file dialect-ingest manifest as JSON. |
| `ROSETTA_TRACE_SYM` | DIAG | asmiigs | `codegen.c`, `dir_data.c`, `expressions.c` | Symbol tracing. |
| `ROSETTA_RESOLVE_TRACE` | DIAG | asmiigs | `resolve.c` | Resolution-ladder tracing. Note that `resolve.c` holds a second, inert copy of the ladder that has already diverged from the live one. |
| `ROSETTA_RESOLVE_TRACE_FILE` | DIAG | asmiigs | `resolve.c` | Destination for the above. |
| `LINK_RELOC_TRACE` | DIAG | linkiigs | `linker.c` | Relocation tracing. |
| `ASM_SETTLE_DBG` | DIAG | asmiigs | `assembler.c`, `codegen.c`, `dir_segment.c` | Settle-loop checksums. Useful: this is how the anonymous-`SCOPE` non-convergence in **ASM-18** was diagnosed. |
| `ASM_AIF_DBG`, `ASM_IF_DBG`, `ASM_EQU_DBG`, `ASM_RELOC_DBG`, `ASM_EXPORT_DBG`, `ASM_SCOPE_DBG`, `ASM_SHIFT_DBG`, `ASM_RELAX_LOCALS_DBG` | DIAG | asmiigs | various | Per-subsystem tracing. `ASM_RELAX_LOCALS_DBG` is read inside the pass-2 branch loop, so it costs a `getenv` per branch. |
| `DUMPIIGS_BLESS` | DIAG | dumpiigs tests | `test_dumpiigs_histogram.c:24` | Prints live histograms instead of asserting, for capturing a baseline. Test-only and legitimate — a bless switch belongs in a test and must never be reachable from a shipped path. |

## Registry — added 2026-08-29 by the ledger remediation

Every variable below was introduced (or first documented) while closing a Phase 2 item.
Each is **default-OFF** and each exists for one of exactly two reasons, which are worth
distinguishing because they age differently:

* an **escape hatch** for a guard that is newly strict, so a caller who genuinely needs the
  old behaviour is not stuck — these are permanent;
* a **test seam**, because the failure the guard catches is not portably reproducible —
  these exist to make an assertion possible and are named in the test that uses them.

None of them changes the emitted bytes when unset.

| Variable | Tool | Ledger | Kind | Effect |
|---|---|---|---|---|
| `ASM_SETTLE_NONCONVERGENCE` | asmiigs | **ASM-19** | escape hatch | `warn` downgrades a layout that never converges from an error back to a warning, and writes the output. The default refuses, because the old warning said the bytes "should NOT be trusted as byte-exact" and shipped them anyway. |
| `ASM_SETTLE_FORCE_NONCONVERGENCE` | asmiigs | **ASM-19** | test seam | Forces the non-convergence branch. Needed because fixing **ASM-18** removed the only known input that reached it, so the guard could otherwise only be asserted *not* to fire. |
| `ASM_RELOC_DBG` | asmiigs | **ASM-29** | diagnostic | `=<name>` or `=1`. For an expression's LEADING symbol, prints which lookup answered (scoped key or bare name), whether the symbol is absolute, its segment, the context segment and the operand text. Written while tracking ASM-29, where the same `GrayRgn equ rgnptr2+4` text classified absolute in pass 1 and relocatable in pass 2: the scoped-lookup blocks try several mangled keys before the bare name, and without this there is no way to see which one answered — or, as it turned out, that the operand text carried a trailing ORCA comment the value evaluator never read. |
| `ASM_AIF_DBG` | asmiigs | **ASM-33** | diagnostic | Also prints `[GOTO-EVAL]` for each open-code `IF cond GOTO label`: the condition text, its resolved value, whether the branch was taken and the target — and `[AIF-TARGET]` when the target label is consumed. |
| `ASM_MACRO_OVERRIDE_DBG` | asmiigs | **ASM-25** | diagnostic | Prints every line reclassified from directive to macro call, with file and line. This is how the twelve colliding names in the corpus were enumerated. |
| `ASM_DIR_TABLE_DBG` | asmiigs | **ASM-24** | diagnostic | Prints every duplicate directive-table name and which row won. 486 distinct names, 83 duplicate rows, twelve of which map to two different ids. |
| `ROSETTA_LINK_BEST_EFFORT` | linkiigs | **LNK-08**, **LNK-10** | escape hatch | Links anyway when an input had relocations dropped for an out-of-range patch site, or when a record-parse failure made liblink re-read a segment as raw data. Both refuse by default; the salvage has to be asked for. |
| `ROSETTA_LINK_ALLOW_DUPLICATE` | linkiigs | **LNK-07** | escape hatch | Restores first-wins for a symbol defined by two objects. The diagnostic naming both addresses is printed either way. |
| `ROSETTA_LINK_WRITE_FAIL_AT` | liblink | **LNK-10** | test seam | Fails the n-th `fwrite` in `liblink_omf_file_write` (0-based), read once per call. A real short write is not portably reproducible, and without this the write-failure path could only be asserted *not* to fire. |
| `ROSETTA_DISK_FORCE` | libdisk | **DSK-07** | escape hatch | Permits writing a 2IMG image whose LOCKED flag (bit 31) is set. The bit used to be read, stored, written back and never consulted. |
| `GSOS_SRC`, `ORCA_AINCLUDE` | asmiigs corpus gate | **TST-10** | required input | Roots of the licensed Apple GS/OS 6.0.1 and ByteWorks ORCA trees. Without both, `asmiigs_gsos_corpus` and `asmiigs_gsos_corpus_masters` exit 77 and CTest records `Skipped` — so a green run on a bare checkout says nothing about them. |

### Previously undocumented, found by the 2026-08-29 sweep

| Variable | Tool | Read site | Effect |
|---|---|---|---|
| `LINKIIGS_BIN` | test drivers | harness | Overrides the linkiigs binary a test driver invokes. Test-only; it does not affect a normal build. |
| `ROSETTA_FIXEDORG_ABS` | asmiigs | — | **Removed 2026-11-16 (ledger ASM-181).** It read a bank-nonzero label as absolute; set, it broke GQuit's match with Apple's shipped START.GS.OS. A label of a fixed-ORG segment is now handled by rule (ASM-179). |
| `ROSETTA_RECORD_LABEL_SETTLE` | asmiigs | registry | Dialect bit: a `RECORD` member label participates in the layout settle walk. **Byte-affecting.** |

The `ROSETTA_*` row above belongs to the same class as the former `ROSETTA_MPW_RECORDS` and
`ROSETTA_ATLOCAL_RELOC` described earlier in this document (`ROSETTA_RELOC_ORG_OFFSET` and
`ROSETTA_RELOC_SHIFT8`, once listed here, were removed with ledger ASM-190): ambient state that changes the
emitted bytes with nothing in the artefact recording it. They are listed here rather than
in the dialect table because they were missed by the 2026-08-28 sweep — which is itself the
argument for recommendation 3 above (stamp the active dialect into the listing header).

Every byte-affecting variable was measured on 2026-11-16 by setting it to `1` and to `0` against the corpus
baselines; see `../internal/ENV_GATE_AUDIT_2026-11-16.md`.

## The load-bearing ones, in detail

### `ROSETTA_MPW_RECORDS` — removed (ledger ASM-189)

This chose whether an operandless `RECORD` (an MPW IIGS directive; ORCA/M has no `RECORD`)
declares a **template** (offsets that advance without emitting storage) or **live
storage**, and with `=1` also defined weak equates for template fields. Unset, `1` and `0`
were three different assemblers, and the project's own test `asmiigs_orca_record_with`
depended on `=0`, a variable no user could discover (DOC-04).

Now there is one reading, MPW's: an operandless `RECORD` is a data module with storage, and a
template always has an operand (MPW 3.0 Assembler Reference pp. 64, 76). Neither the template
reading nor the `=1` field-equate path (which stopped six corpus modules assembling) exists in
any original assembler, so both are gone, with no option to bring them back (owner decision
2026-11-18). The test now declares its template as MPW does, `Layout record 0`.

### `ROSETTA_DCB_LONGEXPR` and `ASM_LAYOUT_SETTLE` — removed

Both were sections here because their off state was silently wrong: a `DCB` count longer
than 31 characters was sliced mid-symbol (ASM-41; a 35-character
`dcb.b header_length-(*-zloader_lc_header),0` crashed the GS/OS loader), and without the
settle re-walk a forward-referenced small `EQU` put a label at `$0802` while every
reference resolved to `$0803`, with exit 0 (ASM-31). Ledger ASM-184 removed both switches;
the whole count expression is always evaluated, and the settle walk always runs.

### `LINK_ALLOW_UNRESOLVED` — a deliberate escape hatch, and why it exists

Unlike most entries here, this one is well-designed and its history is recorded in the
code. Before 2026-07-22, an unresolved external printed `error:` and the linker still
exited 0 and wrote a broken OMF — so any build script running `linkiigs && next-step`
proceeded on a bad binary. The comments at `linker.c:2925-2936` and `:4143-4148` describe
the fix: failure became the default, and this variable downgrades it to a warning while
forcing partial output. A `BRK #$FF` trap sentinel is written at each unresolved site so
calling into one faults cleanly rather than jumping to garbage.

That is the right shape for an escape hatch: safe default, explicit opt-out, and a
mechanism that makes the degraded artefact fail loudly at runtime. The only defect is that
it is documented in source comments and nowhere a user would look — which this document now
remedies.

## The `A2GSPU_*` child environment — variables Rosetta sets, not reads

These are **not** Rosetta variables. `scripts/differential/emulator.py` sets them in the
environment of the `gssquared-fork` child process, so they belong to the emulator's contract
and change what the oracle measures. They are listed here because nothing else in this tree
records them, and because three of them are absent from the emulator's own runtime discovery
verb (`rail env-only` reports 25 of 108 rails) — an agent that trusts that verb concludes
`A2GSPU_STOP_ON_FAULT` does not exist.

| Variable | Set by the driver to | What it controls |
|---|---|---|
| `A2GSPU_SPIKE_FRAMES` | 600 (deterministic mode) | Frame budget. **The only bound on the workload**, and the guest instant a golden hash describes. |
| `A2GSPU_SEED` | fixed | Cold-boot stack-pointer low byte. See the caution below. |
| `A2GSPU_FAKETIME` | fixed | RTC seconds registers; bypasses host clock, timezone and DST. See the caution below. |
| `A2GSPU_OUT_DIR` | per-run temp dir | Relocates the fixed-name `spike_*` artefacts and the text dump. Does **not** cover `gs2-bram.bin`, and **the directory is never created** — a missing path means every artefact write silently fails while the log still prints "wrote …". |
| `A2GSPU_TEXTDUMP` | per-run path | 2048-byte text-page dump: main `$0400-$07FF` then aux. |
| `A2GSPU_STOP_ON_FAULT` | 1 | Halt on a CPU fault. |
| `A2GSPU_TBTRACE` | 1 | Toolbox call trace. **Enabled and then discarded** — the `carry=1` count in this stream is the signal that separates a working boot from a failing one, and nothing parses it (ledger **INT-11**). |
| `A2GSPU_COVERAGE` / `_OUT` | on demand | Execution-coverage bitmap consumed by `deasmiigs --coverage`. |
| `A2GSPU_RUN_BIN` / `A2GSPU_ASSERT` | value harness | Inject a flat binary and assert on memory. This is the path `rt_fixed_fmul_value` uses. |

**Two cautions, both measured.**

*The determinism knobs are not what makes the run reproducible.* Fourteen runs across five
seeds, five faketimes, and both omitted entirely produced the identical hash at 180 and 600
frames. What actually determines the hash is `gs2-bram.bin` — emulated battery RAM the
emulator writes to its **process working directory** and reads back on the next start. At 600
frames, cold and warm BRAM give different hashes. `GssquaredDriver` uses a fresh
`tempfile.mkdtemp()` per run and is therefore always cold and always self-consistent; **that
`mkdtemp` is load-bearing** and must not be replaced with a fixed path. Keep setting seed and
faketime — unset, `A2GSPU_FAKETIME` does fold host wall clock and timezone into guest-visible
state — but treat them as hardening, not as the mechanism.

*Absence of a rail is not absence of an effect.* Setting none of these still produces a
run; headless mode with no `A2GSPU_SPIKE_FRAMES` simply never terminates.

Full analysis, including the emulator-side defects these work around: **Phase 7** of
the maintainer audit ledger in the private development repository.

## Recommended hygiene

These are recommendations with reasoning, not requirements.

1. **CI should pin the byte-affecting set explicitly** rather than relying on absence.
   Absence and `=0` mean the same thing for a default-OFF flag but opposite things for a
   default-ON one, so "we don't set it" is not a reproducible statement.
2. **Nothing in the BYTES table should be set in a shipping environment** unless the
   artefact records it. A build whose dialect is not recorded cannot be reproduced from its
   source alone, which defeats the purpose of a byte-diff gate.
3. **Promote the byte-affecting switches to CLI flags** and echo the active non-default set
   into the assembler's listing header. A listing that names its own dialect turns an
   irreproducible artefact into a self-describing one, and costs one line of output.
4. **`asmiigs --help` should mention that environment variables exist** and point here.
   Currently it mentions none, so a user has no way to discover that ambient state matters.
5. **Retire the diagnostic variables that duplicate each other.** Seven `ASM_*_DBG`
   variables gate per-subsystem tracing; a single `ASM_DEBUG=<subsystem-list>` would be
   discoverable and would remove the per-branch `getenv` in the pass-2 loop.

## Open defects affecting this document

- **DOC-04** — this document's own tracking item: the variables were undocumented, and the
  byte-affecting ones should become CLI flags.
- **L65-01** — EXPR placeholder injection; **LNK-67** removed `ROSETTA_EVAL_EXPR`, whose `=0`
  left placeholder zeros, and refuses `--eval-expr`.
- **ASM-31** — `ASM_LAYOUT_SETTLE=0` produced wrong addresses; ASM-184 removed the
  switch, so the settle walk always runs.
- **CLI-01** — `ROSETTA_HOME` is the only working template-root override and is documented
  nowhere.
- **LNK-06** — (closed) the ExpressLoad writer refuses a segment with relocations instead of
  dropping them; `ROSETTA_EXPRESS_RELOCS` had no consumer and was removed (ASM-190).
