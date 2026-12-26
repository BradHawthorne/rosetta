# GSSquared closed-loop validation — 2026-08-11

Rosetta's preferred emulator discovery was audited against the active
`the GSSquared fork tree` foundation tree.

Validated:

- discovery prefers `gssquared-fork` and still retains the legacy location as
  a fallback;
- Windows UCRT discovery accepts `A2GSPU_UCRT_BIN`, `MSYS2_ROOT`, then the
  conventional MSYS2 UCRT path;
- every completed run returns a `rosetta-emulator-state-v1` telemetry record
  naming the executable, image, platform, frame budget, deterministic inputs,
  process exit code, SHR measurements, and parsed GS diagnostic state;
- a run is successful only when GSquared emits the explicit `GSDIAG` completion
  oracle with `status=OK`; a clean process exit without that verdict is
  `inconclusive`, not a false pass;
- `A2GSPU_TEXTDUMP` is decoded according to its documented format (1KB main
  text page followed by 1KB auxiliary page), rather than treating raw Apple II
  display memory as a host text file. Its byte count and SHA-256 remain in
  telemetry even when the active GS/OS display is graphical;
- `python -m py_compile scripts/differential/emulator.py` passed;
- CTest `rt_fixed_fmul_value` passed through the detected fork, including its
  negative-control value assertion.

Concrete GS/OS 6.0.1 baseline (`the GSSquared corpus gsos601.po`):

- two independent deterministic 600-frame runs produced the same SHR hash
  `2E304BF0147B220A` and `shr_nonzero=32456`;
- both produced `GSDIAG status=OK rc=0 gate=none gsos_err=$0000 brk=0
  scb=640 hash=2E304BF0147B220A`;
- captured E1 regions were byte-repeatable: `$E1/0400` (1024 bytes) SHA-256
  `7bc8d78317bc7a457b44ce2c71adca2f4f7f5a83f62de5ff3121684e1299091c`
  and `$E1/2000` (256 bytes) SHA-256
  `bf8e670f0ae39f3abb08d04e882b0c42d836b17b31ce938338d78d5677abd16b`.

Companion emulator evidence: all 15 built-in Apple II personalities, IIe/IIgs
DualSmoke, the 44-suite non-CPU matrix, and the exhaustive 6502/65C02/65816
timing gates passed in the gssquared/a2engine harness.

Known boundary: the GSplus, KEGS, and MAME drivers remain explicit discovery
stubs. They are not reported as behavioral proof; gssquared is the concrete
closed-loop driver. This baseline proves a deterministic reference boot; the
next graduation gate is installing a freshly Rosetta-built artifact into a
copied image and observing an artifact-specific guest-side assertion.

## GS/OS master-source graduation audit

The first replacement candidate exposed a coverage gap before mutation:

- the historical corpus selected only `.asm` files under `GSToolbox`; GS/OS
  kernel, FST, loader, and driver masters frequently have extensionless names
  such as `ProDOS.FST`, `GQuit.src`, and `Device.Dispatcher.Src`;
- `GSOS_CORPUS_SCOPE=gsos` now discovers these candidates by normalized source
  content (including classic-Mac CR files), while excluding listings, backups,
  seam experiments, history files, and binary data;
- `--fail-on-unsafe-warnings` promotes unresolved expressions, `MULTIDEF`, and
  non-converged layout diagnostics to failures. The compatibility mode still
  records those diagnostics without unexpectedly redefining the older gate;
- the first strict inventory selected 96 self-contained GS/OS masters: 36 were
  accepted, 17 returned hard assembler errors, and 43 more returned zero but
  emitted unsafe diagnostics;
- after implementing ORCA `RECORD`/`WITH`, record-relative `ORG`, qualified
  `EQU *`, embedded-tilde identifiers, PROC-local equates, scoped multi-name
  `ENTRY` tracking, DSECT-over-EQU structure overlays, contextual `LONG`
  disambiguation, repeated-`IMPORT` declaration coalescing, explicit lexical
  PROC state for file-global storage, and exported-data overlays, the same
  inventory now accepts 96/96 with no hard failures and no unsafe diagnostics.
  The final strict-clean pass added open-code AIF target handling with stable
  pass-1 decision replay, correct PROC/outer-label scoping for `_` and `.`
  locals, comparison-before-word-operator precedence, and full logical-line
  retention for continued ENTRY lists. The pass also
  adds the ORCA `SHORTMX`/`LONGMX` spellings, embedded-`$` identifiers, complete
  PROC scope in block-move expressions, and correct 16-bit `PEA #<expr`
  selection, explicit PROC lexical state, one-time SECTION label fallbacks,
  and ORCA-compatible EQU visibility across adjacent PROC boundaries. The
  historical Toolbox gate remains 127/127 accepted;
- the deterministic per-file evidence is generated
  at `build/closed_loop/gsos_master_corpus.json`.

The CTest figure below needs one correction: **`romiigs_gui` does not merely run
long, it hangs.** `ctest -R romiigs_gui` burns its full 1800s TIMEOUT and is
killed (ctest exit 8), so the "~324 Qt tests, ~13 min" estimate in
`apps/romiigs/CMakeLists.txt:37` is wrong under `QT_QPA_PLATFORM=offscreen` on
this machine. The routine gate is `ctest -LE slow`, which completes in **10.7
seconds**; a bare `ctest` wedges for half an hour and then reports failure. The
suite's honest state is *153 applicable green, one hanging, one red by design*.

The adjacent-PROC EQU correction is independently covered by
`asmiigs_orca_dsect_proc_equ`: Rosetta retains an authoritative per-PROC alias
for reused scratch constants while exposing only the first bare spelling as a
streaming compatibility fallback. This removed SCM's five false unresolved
expressions without masking later EQU collisions. The complete applicable
CTest gate is 153/153 passing; `romiigs_gui` (interactive/hanging in this
environment) and the deliberately unrebaselined `byte_diff_ad35driver` oracle
remain excluded. The historical Toolbox corpus remains 127/127 accepted.

The corpus runner now exposes the actual NetBoot sibling-source topology
(`Console` macros/equates and `Logon` fragments) instead of classifying those
masters as self-contained and then invoking them with incomplete include
paths. Typed `IMPORT instance:Record` members are weak offset declarations
until a real `instance DS Record` supplies storage. PROC-local RECORD templates
also receive authoritative scoped member keys, so commonly reused names such
as `pb` do not collide across procedures; nested shorthand aliases remain
one-time fallbacks while fully qualified members retain exact layouts.

Classic-Mac backslash continuation now strips the following physical line's
column indentation before constructing the logical line. This preserves an
expression continuation even when the backslash precedes an un-delimited
column comment; it fixed the SCSI Manager's `table2-table` offsets and several
other GS/OS masters. `RECORD base,DECREMENT` now allocates DS fields downward,
matching the Console Driver's `$100`-based direct-page layout. `ASM_IF_DBG` and
`ASM_EQU_DBG=<name>` expose normalized expressions, resolution/relocation
state, values, segments, passes, and symbol provenance for closed-loop agents.

Core ORCA bare word operators (`AND`, `OR`, `EOR`/`XOR`, and `MOD`) are now
default syntax rather than opt-in compatibility flags. `AND`/`OR`/`EOR` bind
below comparisons, so unparenthesized source such as
`OSFlag=128 OR OSFlag=192` evaluates as two comparisons rather than one
arithmetic operand. Adjacent and implicitly
terminated RECORD declarations preserve independent qualified fields and weak
bare fallbacks; explicitly based templates publish their absolute base, while
operandless records emit real storage with qualified data members. These rules
removed the Init Manager, Console patch, QuickConsole, DOS 3.3, and MS-DOS
false unresolved/duplicate diagnostics without weakening conflicting layouts.

ORCA interface-file `AIF C:name,.target` guards now treat `.target` as
preprocessor control flow rather than an emitted label. Branch decisions are
recorded by statement during pass 1 and replayed in later walks, preventing the
completed symbol table from changing pass-2 control flow. `ASM_AIF_DBG=1`
reports each guard decision and consumed target. Parsed operands now retain the
full 1024-byte logical-line capacity; this prevents long backslash-continued
ENTRY lists from silently dropping their final exported symbols.

`GS.OS/FSTs/ProDOS/ProDOS.FST` now assembles under `--strict-symbols` without
unresolved expressions or frozen `MULTIDEF` symbols and links successfully.
Captured-scope branch relaxation is now the
default (`ASM_RELAX_LOCALS=0` is the archaeology opt-out), and digit-leading
`@` tokens resolve as local labels when that name exists in the active outer
scope while retaining ORCA octal semantics when it does not. This removes the
last inverse-condition-plus-BRL divergence without a hidden environment flag.

The byte-level graduation pass additionally corrected ORCA `STRING PASCAL`
data emission, relocatable external addends and bank selectors, exported EQU
definitions, `*-symbol` relocation cancellation, tempOrg relocation cursors,
and packed-coordinate branches between PROC segments. ORCA's `**` operator is
now parsed as bitwise AND before single-asterisk multiplication; this makes the
entire 498-byte boot procedure match Apple's shipped bytes. Data-directive
expressions now retain the full 1024-byte logical-line capacity instead of
silently truncating at 63 characters; the exact ProDOS SetEOF mask now emits
`$7E24`, matching the reference.

A fresh rebuild and the Apple 6.0.1 disk artifact both expose 22,964-byte
principal load images.

> **CORRECTED 2026-08-11 (later the same day).** The paragraph that stood here
> reported similarity 0.956976 and explained away 988 unequal bytes as `DS.B`
> scratch that "the shipped OMF contains two stale/repeated copies of the boot
> procedure" in. **That was an oracle error, and the conclusion inverted.** The
> reference used (`build/closed_loop/ProDOS.FST.apple601`, and its siblings
> `Pro.FST.disk601` / `Pro.FST.original`, sha `0cfd6dd8…`) is byte-identical to
> the Pro.FST inside **`_fst_roundtrip.po`** — a debug snapshot from an earlier
> round-trip experiment — not to Apple's file. The stale boot-procedure bytes
> were injected by our own tooling.
>
> The real file on `gsos601.po` is sha `eeebd071…` (confirmed independently by a
> raw ProDOS block walk and by CiderPress2) and carries **zeros** there, exactly
> as Rosetta emits. Against it the then-current artifact differed by **one byte**
> at `$0002D0` (`3e` vs `7e` — a dropped `$4000`, the SetEOF mask), which the
> `expr_buf[64]→[1024]` fix closes. Rebuilt: **similarity 1.000000, zero unequal
> spans, 22,964 of 22,964 bytes.**
>
> Always derive the reference from the pristine image, and run a negative control
> that genuinely differs — `gsos602`'s Pro.FST also scores 1.000000 because the
> two releases ship the same load image; `Char.FST` scores 0.027 and is a real
> control.

The copied-image emulator run was the required final proof, and it earned that
status: **it failed, and it found a linker defect the byte comparison could not
see.** With the FST installed, GS/OS logged **32,931 failing toolbox returns**
against Apple's 66. Cause: `liblink` already refuses to emit GLOBAL `$E6` /
ENTRY `$F4` / EXPR `$EB` records into a load file (`liblink.c`, `if
(!file->is_load_file)`, documented at `liblink.h:319`), but `linker.c` set that
flag **only for `--format s16`**, so every other final link shipped symbol
records the System Loader rejects with `$110A`. The new `--load-file` flag sets
it; output drops 44,671 → 38,986 bytes and the failure count drops to **66,
Apple's exact number**.

**Two measurement warnings, both learned the hard way here.** `GSDIAG
status=OK rc=0 gate=none gsos_err=$0000 brk=0` was reported for EVERY failing
variant, including the 35,809-failure one — it is a completion verdict, not a
success oracle. And the SHR hash tracks the FST file's **presence and size, not
its content**: a deliberately corrupted FST hashes identically to a good one of
the same length, and deleting the FST entirely still boots "clean". Judge these
runs by counting `carry=1` in the `A2GSPU_TBTRACE` stream, which
`scripts/differential/emulator.py` already enables and then discards.

Still broken, separately: `--format expressload`. `link_write_expressload`
(`linker.c:4357`) writes `seg->data` raw and never goes through
`liblink_omf_file_write`'s body builder, so it emits **no relocation records at
all**; that path still scores 35,809 failures and needs its own fix.

`LINK_RELOC_TRACE=1` exposes each flat and multi-segment intra/inter-segment
fixup. `omf_image_attribution.py` materializes explicit relocation addends by
default, attributes every unequal span to a linked section, and offers
`--show-spans` and `--raw-reloc-sites` for exhaustive inspection.

AD3.5Driver now also assembles under `--strict-symbols` with zero unresolved or
duplicate-symbol errors and reaches a layout fixpoint. Its remaining warnings
are explicit out-of-range `BRA` expansions. The existing
`byte_diff_ad35driver` reference is a Rosetta-generated historical snapshot,
not Apple-shipped truth, and correctly remains red after the RECORD/scoping
corrections; it has not been rebaselined without an independent behavioral or
shipped-image oracle.

The OMF attribution tool now handles ordinary ExpressLoad files by selecting
the unique largest load segment and reporting the full segment inventory and
selection. Equal-sized ties remain a hard ambiguity error.
