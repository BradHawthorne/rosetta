# asmiigs source dialects

asmiigs reads three historical 65816 source dialects for the Apple IIGS. It also
has its own extensions. This page records what each dialect means by each
construct, where that meaning comes from, and what asmiigs does today. It covers
operators, expressions, directives, macros and literals.

**Rule.** A compatibility dialect is exact to its original. Its meaning is cited
from the original manual, from bytes in a shipped Apple binary, or from the
original assembler's source. "Rosetta" rows are extensions. They are named here
so they never silently change what an original-dialect file means.

## Sources

| Key | Source | Locator |
|---|---|---|
| CPW | Cortland Workshop (APW) Assembler Reference, Pre-Aloha draft, 6/20/86, Apple Cortland Documentation vol. 6 | pp. 4-8 and 4-9 (PDF p. 72); pp. 6-20 and 6-21, AGO and AIF; p. E-2, Duplicate Label. Mirror: `mirrors.apple2.org.za/.../Volume 6/v6_03_CPWAssemblerReference.pdf`, sha256 `d773d3f3526ce7c932bff0176dc8a67fa6993aeed2a876a4d17d4feed8789714` |
| FEVAL | ORCA/M 2.1 assembler source, FEval.asm | EV3A-EV3F (logical lines 425-465): shifts. ICP/NSP 1241-1246: `|` at multiplication precedence |
| ST2 | GS/OS 6.0.1 shipped System Tools 2 | Disk 4 at 0x360a2; Disk 7 at 0x303ca and 0xb23ca: `89 20 D0 02 29 20 29 27 09 40` |
| ATP | GS/OS 6.0.1 source, ATP_includes.aii:1819 | `and #atpxobit|7`, where atpxobit = $20 |
| INST | Apple Installer, Disk_1 INSTALLER segment Main | `A9 FF EF` for `lda #bPreventBoot--$FFFF` (ledger ASM-127) |
| DOS33 | GS/OS 6.0.1 DOS3.3.FST copy_tbl | `$E418` / `$00FC` for `++ ... << n` chains (ledger ASM-169) |
| M16A | Apple AIIGSIncludes M16.UTIL v2.0R3 (MPW) | `pea &addr[2:255]>>16`: MPW spells the high word with `>>` |
| ORCAM20 | ORCA/M 2.0 Assembler Reference (Byte Works; `GS-04 ORCA_M 2.0.pdf`, sha256 `df2c7a84f345f1a873fe16c75aceb97865173c2cff242ea235e60eaf1dd6771f`) | chapter 18 pp. 307-315 (operands, expressions, constants); chapter 19 pp. 317-334 (directives); chapter 20 pp. 335-354 (macros); p. 471 error levels; p. 472 Duplicate Label |
| MPW30 | Macintosh Programmer's Workshop 3.0 Assembler Reference (Apple, 1988; bitsavers `pdf/apple/mac/developer/MPW/MPW_3.0_Assembler_Reference_1988.pdf`, sha256 `8f808f376e8fad4ce5f44cb2b62fd93b5e09df0046c6839250bc54771cdbfd43`) | p. 17 @-label scope; p. 64 RECORD/ENDR data module; p. 68 EQU and SET; p. 76 RECORD/ENDR template; pp. 81-82 template types, WITH; p. 176 GOTO and IF...GOTO outside macros; pp. 16-17 module scope of labels and EQUs (ASM-246, ASM-247); p. 98 CASE OBJECT; p. 145 the SETA functions; pp. 154-157 &NEWSYMTBL, &ENTERSYM, &FINDSYM, &DELSYMTBL and p. 171 &SYSVALUE, &SYSFLAGS (ASM-248, ASM-249); p. 157 SETC string expressions; pp. 154, 160, 161, 164 &STRTOINT/&S2I, &INTTOSTR/&I2S, &LOWCASE/&LC, &UPCASE/&UC (ASM-250). The MC68000 assembler from which MPW IIGS AsmIIGS took its directive language (WWDC 1990, "MPW IIGS tools look and feel as close to their MPW counterparts as possible"); no MPW IIGS Assembler Reference is in reach, so an MPW30 citation for MPW IIGS is checked against the 6.0.1 corpus and shipped bytes |
| MPW30R | Macintosh Programmer's Workshop 3.0 Reference, vols. 1 and 2 (Apple, 1988; bitsavers `pdf/apple/mac/developer/MPW/MPW_3.0_Reference_Volume_1_1988.pdf`, sha256 `bc7a93a6857c23013cd3f8a4b7b7a187d07420744358e060176021418bea69be`; `MPW_3.0_Reference_Volume_2_1988.pdf`, sha256 `624a3b47dcf597d128092ac1f657461f2c78e0e0f45373f2e5884f449e5a60e7`) | vol. 2 pp. 23-24 Asm options: `-w` = PRINT NOWARN, `-wb`, `-print [NO]WARN` (ledger ASM-245); vol. 1 PDF p. 192 and vol. 2 pp. 141-142 MPW Shell number forms (`$`/`0x` hex, leading `0` octal, `0b` binary; LNK-75, inference only for LinkIIGS) |
| MPW32RN | MPW 3.2 Assembler Release Notes (Apple, April 1991; bitsavers `pdf/apple/mac/developer/MPW/MPW_3.2/MPW_3.2_Assembler_Release_Notes_199104.pdf`, sha256 `235a4b340c1b2d92347fe16de70fd07556e7b7bd61be8c071138a8eece2410f9`) | "New Parameter and Syntax for Module Directives": the RECORD keyword list and the data-module/template rule |
| M16O | ORCA AppleUtil\M16.Util, M16.Util2, ORCAInclude\m16.ORCA | `dc I1'$F4',I2'(&REST)|-16'`, `lda #(&REST)|-8`, `pea &addr|-16`, `pea +(~c&SYSCNT+1)|-16` |

## The `|` operator (implemented, ledger ASM-178)

| Dialect | Meaning of `a|b` | Precedence | Evidence |
|---|---|---|---|
| ORCA/M | bit shift: a*2^b. Positive b shifts left, negative b shifts right (arithmetic, ORCA 32-bit constant rules). `!` is a synonym. | Term level, with `*`, `/` and `.AND.`, left to right. `a+b|-16` is a+(b|-16). `2*3|1` is 12. | CPW p. 4-8/4-9; FEVAL |
| APW | Same as ORCA/M. The APW assembler is the ORCA/M assembler. | Same | CPW |
| MPW IIGS | Bitwise inclusive OR. | One level with `&`, `^`, `<<` and `>>`, below `+` and `-`. `++` (OR) and `--` (XOR) sit one level lower. | ST2 + ATP: `$20|7` assembles to `29 27`. `++`/`--`: INST, DOS33 |
| Rosetta | Not redefined. A native-syntax choice is reserved for the owner (see the native syntax design). | | |

The 6.0.1 sources show the split. A census of every infix `|` in the GS/OS source,
the ORCA libraries and orca-compat found:

- The ORCA libraries (M16O) use `|` only as a shift.
- MPW files use `|` only as OR: netprinter.aii `#2|('L'<<8)`; Installer Main.asm and MainSub.asm `bA|bB|bC`; ATP_includes.aii.
- MPW's own M16.UTIL (M16A) uses `>>16` where ORCA's uses `|-16`.
- DialogMgr special.macros has an `ldy &addr|-16` in a branch that is never taken (dead).
- No source uses infix `!`.

### How asmiigs chooses

1. **Per file.** Each source file is classified by its own statements
   (`ingest_expr_dialect_file`, apps/asmiigs/src/ingest.c):
   - ORCA-only operations: `keep`, `mcopy`, `copy`, `append`, `gequ`, `aif`,
     `ago`, `amid`, `asearch`, `ainput`, `start`, `privdata`, `private`,
     `using`, `objcase`, `absaddr`, and `dc` with a typed operand such as `I2'`.
   - MPW-only operations: `proc`, `endp`, `func`, `endf`, `record`, `endr`,
     `endm`, `include`, `import`, `export`, `temporg`, `elseif`, `endif`,
     `goto`, `with`, `endwith`, and sized `dc.`, `ds.` and `dcb.`.
   - A file is ORCA if it has ORCA votes and MPW votes are at most a quarter of
     them, and MPW the other way round.
   - Otherwise it is undecided. An undecided include inherits its includer's
     dialect, and an undecided main input is MPW.
2. **Macros.** A macro body is evaluated in the dialect of the file that
   *defined* it, wherever it is expanded. An ORCA M16.Util `PushLong` expanded
   in an MPW file still shifts.
3. **Overrides.** `--bind-pipe orca|mpw` binds every file. So does
   `--dialect-orca` / `ROSETTA_DIALECT_ORCA=1`, which selects ORCA. An explicit
   `--bind-pipe` beats the master switch.
4. **Evidence.** The ingest report (`--ingest-report`) gives:
   - `bindings.pipe` = `per_file` / `source` when no override is set;
   - every file's vote as `expr_dialect` (`ORCA`, `MPW` or `undecided`).

ORCA relocatable operands: `F|N` is emitted as a relocation with shift N for N
= ±8 or ±16 when F is one factor (a label, an import, a number or one
parenthesised group, optionally after a unary sign). This is the same record
the explicit `F>>16` produces. Any other relocatable pipe operand is a located
error, never a guessed constant.

**Proof (2026-11-16).** All 323 corpus assemblies (toolbox `.asm`, toolbox
`.a/.aii`, GS/OS masters) were built two ways:

- with the per-file asmiigs on the original ORCA libraries;
- with the previous asmiigs (build-dev 8719b28a) on a copy of the ORCA libraries
  in which each of the 17 `|-N` sites was rewritten as `>>N`.

All 323 objects are byte-identical and every return code matches. The 31
modules whose blessed hash moved are therefore exactly the ORCA-library `|-N`
sites:

- 6 toolbox `.asm`;
- 17 printer-driver `.a/.aii`;
- 8 GS/OS masters: Others.aii, SCSI Driver Mgmt and main, SCSIM.Entry, Mgmnt, Misc, Shutdown and Startup.

The SCSI Manager (1meg) load file links to sha256 `7406dd4d…` with no override
of M16.Util.

## Operator matrix (other operators)

| Construct | ORCA/M / APW | MPW IIGS | asmiigs today | Evidence / status |
|---|---|---|---|---|
| `++` | not an operator: `+` then unary `+`, so `5++3` = 8 | inclusive OR, below the shifts | per file (ASM-180): ORCA/APW file a+(+b), MPW file OR | DOS33, ASM-169; CPW p. 4-8 (unary sign on a term) |
| `--` | `-` then unary `-`, so `5--3` = 8 | exclusive OR | per file (ASM-180): ORCA/APW file a-(-b), MPW file XOR | INST, ASM-127; CPW p. 4-8 (unary sign on a term). Same choice rules as `|`: per file, macro body in its defining file's dialect, `--dialect-orca` makes every file ORCA; `--bind-pipe` moves only `|`. |
| `<<` `>>` | not in CPW's grammar | shifts | accepted in every file | M16A (MPW) |
| `.AND.` `.OR.` `.EOR.` `.NOT.` | logical (boolean) | — | logical | CPW p. 4-8 |
| `&` | not an operator in operands (`&` starts a macro symbol) | bitwise AND | bitwise AND | CPW grammar; ledger |
| `^` | — | XOR (binary), bank byte (unary) | as MPW; unary `#^` in both | CPW p. 4-8 (`#^` bank selector) |
| `#<` `#>` `#^` | byte selectors after `#` | same | same | CPW p. 4-8 |
| a relocatable or imported address as an operand of `|` (MPW OR), `&`, `^`, `++`, `--`, `*`, `/`, `**` (ORCA) | — | not representable in a load file | **located error** (ASM-179) | A load-file relocation can only add the load address, optionally shifted, so no OMF record can carry these. Allowed: `>>8`/`>>16`, `<`, `>`, `^` (byte selectors), ORCA `F|N` shifts, a difference of two labels in one segment, `|label` (absolute-addressing prefix), labels of a fixed-ORG segment and TEMPORG labels (known numbers). Corpus census: 0 sites. |

## Literals and constants (implemented, ledger ASM-182/183)

ORCA/M and APW rules come from the ORCA/M 2.0 Assembler Reference (key ORCAM20 below), chapter 18,
pp. 311-315. Every example the manual gives with a value is a regression check in
`asmiigs_dialect_literals`.

| Construct | ORCA/M / APW (ORCAM20) | MPW IIGS | asmiigs |
|---|---|---|---|
| `%` binary, `@` octal, decimal, `$` hex | p. 314-315 | `$`, `%` and decimal appear in Apple's MPW sources (`@` octal not cited) | as cited |
| `*` | location counter, first byte of the instruction (p. 313) | same | same |
| comparisons `= <> < > <= >=` | lowest precedence, result 0 or 1 (p. 311-312) | — | ORCA meaning, checked |
| `.AND.` `.OR.` `.EOR.` `.NOT.` | logical (word truth values), result 0 or 1 (p. 312-313) | — | logical, checked |
| character constant | delimited by `'` **or** `"`; a doubled delimiter is the delimiter; first character most significant; more than four characters keep the **first** four (`'This is a character constant'` = 1416128883, p. 315) | `'…'`, first character most significant, as in the shipped Installer (`A5`, ledger ASM-127) | ORCA rules in ORCA files (ASM-182). In MPW files `"…"` keeps asmiigs's older two-character reading; no MPW manual or shipped byte has been found to cite, and no 6.0.1 source uses `"…"` in an expression |
| an operand the parser cannot read (`"A"` in an MPW file, `'abc`, a dangling `5+`) | error | error | **located error** in instructions, EQU/GEQU and the data directives (ASM-183); before, EQU/GEQU and DC defined or emitted a silent 0 |
| `#<` `#>` `#^`, `/` for `#>` | p. 309 | `#<` `#>` `#^` | as cited |
| `!` for `|` | p. 309, 312 | — | as cited (ASM-178) |

## Directives

### ORCA/M and APW (ORCAM20 chapters 19-20)

Every directive the manual describes, with the number of uses in the 663 MPW-classified 6.0.1 source
files (a shared spelling) and asmiigs's status. "Recognised" means asmiigs has the directive; its
behaviour is cited only where a row elsewhere on this page says so. No 6.0.1 source and no gsos601 build
uses any of the directives asmiigs lacks, so none of them is on gsos601's path.

| Directive | ORCAM20 | uses in MPW files | asmiigs |
|---|---|---|---|
| `ABSADDR` | p. 318 | 0 | recognised |
| `ALIGN` | p. 318 | 0 | recognised |
| `ANOP` | p. 319 | 2 | recognised |
| `APPEND` | p. 319 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `CASE` | p. 319 | 10 | recognised |
| `CODECHK` | p. 319 | 2 | recognised |
| `COPY` | p. 319 | 1 | recognised |
| `DATA` | p. 320 | 0 | recognised |
| `DATACHK` | p. 320 | 87 | recognised |
| `DC` | p. 320 | 6 | recognised |
| `DIRECT` | p. 325 | 0 | recognised |
| `DS` | p. 325 | 181 | recognised |
| `DYNCHK` | p. 325 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `EJECT` | p. 326 | 2384 | recognised |
| `END` | p. 326 | 558 | recognised |
| `ENTRY` | p. 326 | 7895 | recognised |
| `EQU` | p. 326 | 23553 | recognised |
| `ERR` | p. 327 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `EXPAND` | p. 327 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `GEQU` | p. 327 | 0 | recognised |
| `IEEE` | p. 328 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `INSTIME` | p. 328 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `KEEP` | p. 328 | 0 | recognised |
| `KIND` | p. 328 | 0 | recognised |
| `LIST` | p. 329 | 0 | recognised |
| `LONGA` | p. 329 | 5065 | recognised |
| `LONGI` | p. 329 | 3313 | recognised |
| `MEM` | p. 329 | 1 | **not implemented** (an unknown-operation error, never silent) |
| `MERR` | p. 330 | 0 | implemented: the maximum MNOTE error level tolerated, 0-255, default 0 (ASM-196) |
| `MSB` | p. 330 | 125 | recognised |
| `NUMSEX` | p. 330 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `OBJ` | p. 330 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `OBJCASE` | p. 330 | 0 | recognised |
| `OBJEND` | p. 331 | 0 | recognised |
| `ORG` | p. 331 | 33 | recognised |
| `PRINTER` | p. 332 | 3 | **not implemented** (an unknown-operation error, never silent) |
| `PRIVATE` | p. 332 | 0 | recognised |
| `PRIVDATA` | p. 332 | 0 | recognised |
| `RENAME` | p. 332 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `SETCOM` | p. 333 | 0 | recognised |
| `START` | p. 333 | 0 | recognised |
| `SYMBOL` | p. 333 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `65816` | p. 334 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `65C02` | p. 334 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `TITLE` | p. 334 | 850 | recognised |
| `USING` | p. 334 | 0 | recognised |
| `ACTR` | p. 346 | 1 | recognised |
| `AGO` | p. 347 | 0 | recognised; open code per ASM-191 below |
| `AIF` | p. 348 | 0 | recognised; open code per ASM-191 below |
| `AINPUT` | p. 348 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `AMID` | p. 349 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `ASEARCH` | p. 349 | 0 | **not implemented** (an unknown-operation error, never silent) |
| `GBLA` | p. 350 | 19 | recognised |
| `GBLB` | p. 350 | 0 | recognised |
| `GBLC` | p. 350 | 0 | recognised |
| `GEN` | p. 350 | 0 | recognised |
| `LCLA` | p. 351 | 71 | recognised |
| `LCLB` | p. 351 | 0 | recognised |
| `LCLC` | p. 351 | 81 | recognised |
| `MACRO` | p. 351 | 3076 | recognised |
| `MCOPY` | p. 351 | 0 | implemented: an ordered list of up to four libraries, searched lazily (ASM-202); an error in an MPW file |
| `MDROP` | p. 352 | 0 | implemented (ASM-202); an error in an MPW file |
| `MEND` | p. 352 | 2998 | recognised |
| `MEXIT` | p. 352 | 57 | recognised |
| `MLOAD` | p. 352 | 0 | implemented (ASM-202); an error in an MPW file |
| `MNOTE` | p. 353 | 0 | implemented: prints the message; a level above `MERR` fails the assembly (pp. 330, 410; ASM-196); an error in an MPW file |
| `SETA` | p. 353 | 303 | recognised |
| `SETB` | p. 353 | 0 | recognised |
| `SETC` | p. 354 | 112 | recognised |
| `TRACE` | p. 354 | 14 | recognised |

`65816` and `65C02` take `ON`/`OFF` as their operand and are not in asmiigs's
directive table (an error: "Expected mnemonic or directive").

### MPW IIGS

No copy of the MPW IIGS Assembler Reference (APDA-16, still sold, not redistributable) is
available to this project, so MPW rows are cited from the 6.0.1 sources Apple assembled with it and from
shipped bytes, as the `|` row is. The most used MPW-only directives in the 663 MPW files are `DC.W`
(28465), `DC.B` (22431), `DC.L` (11462), `IMPORT` (10142), `EXPORT` (8528), `ENDP` (6164), `PROC`
(5952), `DS.B` (3551), `INCLUDE` (1904), `DS.W`, `DS.L`, `IF`/`ELSE`/`ENDIF`, `WITH`/`ENDWITH`,
`RECORD`/`ENDR`, `STRING`, `MACHINE`, `LONGA`/`LONGI` (shared). All 323 corpus assemblies are
byte-stable against blessed baselines, and the GS/OS modules gsos601 builds are compared with
Apple's shipped files (gsos601 tests `gquit_gss`, `initmgr_gss`, `resmgr_static`, `ram5_gss`).

`RECORD`, `ENDR`, `WITH`: MPW only. ORCA/M 2.0 has none of them (ORCAM20 chapters 19-20), nor
has the APW assembler (CPW chapter 5, pp. 5-1 to 5-19, lists every directive), so on a line read as
ORCA/APW `RECORD` is an error rather than an MPW directive (ledger ASM-189). In MPW, the operand
decides (MPW30 p. 76, MPW32RN): `name RECORD` with no operand, or with `EXPORT` or `ENTRY`, is a
**data module**, storage at its link position (ENTRY when neither is given, p. 64); `name RECORD`
with an offset expression, `{origin}`, `IMPORT` or an undefined label is a **template**, offsets
without storage, whose body is `DS`, `ORG`, `ALIGN`, `EQU` and `SET`. Shipped bytes agree: the GS/OS
Loader's `Data.a` `Globals Record` is live memory (`boot_flag dc.w 'GB'`). A record without `ENDR`
ends at the next `PROC`/`FUNC`/`MAIN`, the next `RECORD`, or `END` (p. 64; the 6.0.1 tree closes 144
records with the next `RECORD`, one with `PROC`, one with `END`); an instruction inside a record is
an error, since "data modules may contain only directives" (p. 64). Fields are reached as
`name.field` or inside `WITH` (pp. 81-82). The 6.0.1 tree has 500 `RECORD` lines, all in MPW files:
237 with a number, 190 `EXPORT`, 57 with no operand, 12 with a label, 2 `IMPORT`, 2 `ENTRY`.
Not implemented, and used nowhere in the corpus: the `MAIN` and `FORCEACTIVE` keywords (MPW32RN).

Shared spellings whose meaning differs by dialect and so need per-dialect rows (not yet cited row by
row): `DC` (ORCA typed `DC I2'…'` against MPW `DC.W`), `DS`, `END`, `ENTRY`, `ORG`, `CASE`, `MSB`,
`KIND`, `ALIGN`.

### Warnings: `-w` and `PRINT NOWARN` (ledger ASM-245)

MPW Asm's `-w` is "Suppress warning messages (same as PRINT NOWARN)" (MPW30R vol. 2 pp. 23-24).
asmiigs accepts `-w` (long form `--nowarn`) before or after the source, and `PRINT NOWARN` and
`PRINT WARN` switch it inside a file; the object is the same either way. `-wb` (branch warnings
only) is not accepted: asmiigs has no MPW branch-warning class to match (tool_gap).

### Labels, equates and character constants (ledger ASM-192)

| Rule | ORCA/M and APW | MPW IIGS | asmiigs |
|---|---|---|---|
| Backslash in a character constant | An ordinary character; a constant is its delimiters and a doubled delimiter (ORCAM20 p. 315) | An ordinary character: Apple's Installer assembles `ScriptHelpEnd equ '\\'` (Installer.Equates:474) as `$5C5C` | No escapes in any dialect |
| A name given a second EQU of a different value | "Duplicate Label [4] ... Any use of the label will result in the first definition being used" (ORCAM20 p. 472; CPW p. E-2) | An EQU "may not be redefined in another EQU directive within its scope"; the same value only warns (MPW30 p. 68) | Keeps the first value and reports MULTIDEF. Re-reading the same line on a later pass is a convergence update, not a redefinition. A name reused in another PROC is another PROC-scoped symbol |
| `_name` and `~name` labels | Ordinary label characters ("_ and ~ are considered alphabetic", Asm65816 2.1.0 Forml.asm:120) | An @-label's scope "extends ... to the nearest label that doesn't begin with @" (MPW30 p. 17) | Ends the @ scope. Window.a: 0 rows differ from the scope oracle, 95 without the rule |
| A bare label inside RECORD/ENDR | (no RECORD) | A template label is the offset where it stands (MPW30 p. 76) | Defined on every pass, so a forward `ORG` or a field that grows after pass 1 cannot leave a stale offset |

The four environment switches that chose another reading (`ROSETTA_CHAR_ESCAPES`,
`ROSETTA_EQU_REDEF`, `ROSETTA_UNDERSCORE_ENDS_SCOPE=0`, `ROSETTA_RECORD_LABEL_SETTLE` unset) are
removed. Open: ORCA rates a duplicate label error level 4, and MPW forbids the redefinition, but asmiigs
reports it as a warning and exits 0. Making it an error changes exit codes, so it is a separate decision.

Use `--strict-symbols` to reject a second plain code label in the same scope before object
output. This includes a source line read twice through INCLUDE in one pass. Labels in separate
procedures, macro-local labels and later layout passes retain their usual scope.

### Where the operand ends, and comment lines (ledger ASM-198)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | The first blank outside a string ends the operand; whatever follows is the comment, with no `;` needed, whatever its first character. There is no BLANKS switch. `*`, `;` or `!` in column 1 makes the line a comment. | ORCAM20 p. 25 ("There must be at least one space between the operand (or op code, if there is no operand) and the comment ... Some assemblers require semi-colons before the comment; ORCA does not"), p. 315 ("In-line comments can start in any column past the first space after the operand field"), pp. 26, 307 (comment characters) |
| MPW IIGS | `BLANKS ON` (the default) lets an operand contain blanks; `BLANKS OFF` ends it at an unquoted blank, except after a comma (ASM-120). `IF bool-expr GOTO label`, `ELSEIF` and `WHILE` take a multi-word operand. `!` in column 1 is not a comment. | MPW30 p. 24 (a comment line has `*` or `;` in the first character position), pp. 176-179 (IF ... GOTO, ELSEIF, WHILE) |

asmiigs applies the ORCA rule by the file's dialect (the ASM-178 vote) to every statement: instruction,
directive and macro call. MPW's own IF, ELSEIF and WHILE keep MPW's operand grammar in any file, and Rosetta's `_TOOL`,
`_GSOSREC` and `_GSOSCALL` keep theirs (ROSETTA_NATIVE_SYNTAX.md); ORCA's AIF follows ORCA's rule. Before ASM-198 a comment beginning with a digit, sign or parenthesis was read as more
operand: `lda #1 +2 bump` assembled as `LDA #3`, and ORCA's own Asm.asm (`DO<TAB>AND<TAB>     7 - global
label`) passed `AND 7 - global label` to its DO macro.

### APPEND (ledger ASM-200)

| Dialect | APPEND | Evidence |
|---|---|---|
| ORCA/M | `APPEND pathname`: "Processing is transferred to the beginning of the file pathname. Any lines following the APPEND directive in the original file are ignored." Unlike COPY, assembly does not come back. A file that cannot be opened is "File Could not be Opened". | ORCAM20 p. 319 (APPEND, COPY), p. 479 |
| APW | Same directive ("Append a source file"). | CPW 5-14 |
| MPW IIGS | No APPEND. | MPW30 (no such directive) |

asmiigs finishes the file holding the APPEND and opens the named one in its place, so when it ends,
reading resumes after the COPY that brought in the appending file, or the assembly ends. In an MPW file
APPEND is an error.

### Macro libraries: MCOPY, MLOAD, MDROP (ledger ASM-202)

| Dialect | Macro libraries | Evidence |
|---|---|---|
| ORCA/M | `MCOPY pathname` places a file "in a list of available macro libraries. If an operation code cannot be identified, the macro files in the list are loaded into the macro buffer in sequence ... The search begins with the macro file in memory, proceeds to the first file in the list ... No more than four macro libraries can be active at any one time." `MDROP` removes a file from the list; `MLOAD` lists it if needed and loads it. Errors: "Macro File Not In Use", "Too Many MACRO Libs", and "File Could not be Opened", raised where a search first reaches the file ("a macro file is not loaded into memory until a macro is found"). | ORCAM20 pp. 351-352, 474, 477, 479 |
| APW | The same three directives, same wording. | CPW 6-2, 6-3 |
| MPW IIGS | None of the three. | MPW30 (no such directives) |

Where the manual is silent, asmiigs follows the Asm65816 2.1.0 source:

- A name already in the list is not added again. A new one takes the highest free of four slots, so the
  search order is MCOPY order until an MDROP frees a slot (FSntx.asm MCPY0).
- MDROP of a name not in the list is "Macro File Not In Use". MDROP of the library in the buffer purges it
  from the buffer (FSntx.asm MDROP1, SMDRP). The 2.0 manual (p. 352) says it is left there and still
  searched; the shipped code does not do that, and asmiigs follows the code.
- A search tries the library in the buffer, then the slots in order, loading each; inside a macro
  expansion only the library in the buffer is searched (FMcro.asm SFMAC).
- A library file is indexed by its MACRO headers; any other line in it is ignored, and a name it defines
  twice resolves to the later definition (File.asm LoadMacros).

asmiigs reads a library file once, the first time it is named, and finds its macros by the list as it
stands at each op code. In an MPW file the three directives are errors. Not modelled: ORCA applies MDROP
only on pass 2, so in its pass 1 a dropped library is still searched (FSntx.asm MDROP1); the end result,
an error at the later use, is the same. A library macro named like a built-in instruction or directive
still overrides it here (ASM-25); ORCA never looks for a macro when the op code is one of its own
(p. 351, "If an operation code cannot be identified") -- recorded as a tool gap.

### Dotted macro names (ledger ASM-203)

| Dialect | Macro names | Evidence |
|---|---|---|
| ORCA/M | "The macro name may be any sequence of keyboard characters except blanks or the & character. It may contain any number of characters." ORCA's own Asm.mac defines `~LDA` and `~LDA.H`, `~OP` and `~OP.H`, `~STA` and `~STA.H`. | ORCAM20 p. 335; Asm65816 2.1.0 Asm.mac |
| MPW IIGS | "The macro name must follow the rules for identifiers given in Chapter 2." A prototype such as `BMOVE.&size &src, &dest, &len` gives a suffix parameter. | MPW30, macro prototype statement |

In an ORCA file a macro name runs to the first blank or `&`; `.&name` still opens a suffix parameter
(ledger ASM-28). An op code holding a `.` is taken whole when a macro of exactly that name can be found.

### Label attributes L: and C: in operands (ledger ASM-204)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | "An attribute is coded as an attribute letter, a colon, and the label or symbolic parameter it is to evaluate ... Attributes may be used in operands in the same way that a constant is used." "The count attribute of a defined label is one" (undefined: zero). "The length attribute of a label is the number of bytes generated by the line that defined the label." | ORCAM20 pp. 343-344; Asm65816 2.1.0 FEval.asm SATRB, FPas1.asm (`LLBL = LENGTH`) |

In an ORCA file `L:label`, `C:label` and `T:label` in an operand are read as attributes, outside quotes and at
the start of a term. `L:` is the bytes the defining line generated itself (an EQU, ANOP or START line: 0; a
macro-call line: 0, its body lines carry their own labels). A data area named in `USING` lends its labels'
lengths (FMcro.asm `LDX #L:LINE-1`). The value is an absolute constant, never relocated. Refused with an
error (tool_gap): `T:label`, and `L:` of a label this segment cannot see, which ORCA/M hands to the linker as
an OMF length-attribute expression. Symbolic parameters (`L:&p`, `C:&p`, `S:LONGA`) are the macro
preprocessor's, unchanged.

### Quoted macro arguments (ledger ASM-205)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | An actual parameter that starts with `'` or `"` is stored without its enclosing quotes, a doubled quote inside standing for one; a quote that does not start the parameter is kept (`#'A'`). The manual's DW expansion: `msg dw 'Hello, world.'` -> `dc c"Hello, world."`. | ORCAM20 p. 344; Asm65816 2.1.0 FMcro.asm EN7-EN15 (STEVL/STEV), FSntx.asm SWORD2 W4-W6, SQUOT |

A call in a file whose dialect is ORCA/M (ASM-178) uses the ORCA argument rules when no policy was given
explicitly (`--dialect-orca`, `--macro-args`, the in-source switch); an explicit policy still wins.

### Label attributes in conditional assembly (ledger ASM-206)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | `C:name` of a label is 1 once the label is defined and 0 otherwise; `L:name` is the length of the line that defined it. The same answers hold in open-code `AIF`, in a macro's `AIF`, `SETA` and `SETB`, and in operands (ASM-204). | ORCAM20 pp. 65, 343-344; Asm65816 2.1.0 FEval.asm SATRB LB2 (count 1 for a found label), LB4-LB7 (an unresolved `C:` is the constant 0) |

asmiigs answers these through the same scope ladder and USING rung as the operand evaluator, so a label
of the current segment counts. A label defined later in the source reads 0 in open code (ORCA/M has not
seen it yet); in a macro body asmiigs keeps its previous answer (inference_only, ledger ASM-206).

### `~` and labels (ledger ASM-207)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | A label starts with a letter, `~` or `_` and continues with letters, digits, `~` or `_`, so `~1` and `~~9` are labels. The assembler's expressions have no `~` operator; one's complement is the `$C5` character (ASM-133). | ORCAM20 Assembler Reference label syntax and expression syntax pp. 311-312; the `~expr` operator of p. 222 belongs to shell expressions |

ORCA's ADD4/SUB4 macros branch to `~&SYSCNT` (`BCC ~1`). In an ORCA-dialect file asmiigs reads `~`
followed by a digit or `~` as the start of a label; other dialects keep `~` as bitwise NOT.

### SETB operand substitution (ledger ASM-208)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | SETB evaluates its operand after symbolic-parameter substitution, exactly as SETA does, so `&M SETB "&A"="M"` compares the parameter's value. A quoted string is a number (up to four characters), so the comparison is case-sensitive. | Asm65816 2.1.0 FSntx.asm SETA1/SETB1 (OPRF then FEVAL), FEval.asm STREV |

### `.NOT.` in conditional assembly (ledger ASM-209)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | `.NOT.` negates the following factor: 1 if it is false, 0 if it is true. It applies in macro SETA, SETB and AIF as in operands, so `AIF .NOT.&M,.B` branches only when `&M` is 0. | ORCAM20 p. 313; Asm65816 2.1.0 FEval.asm EV5 (SLOGK, EOR #1) |

### DC repeat counts and the A type (ledger ASM-210)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | A DC item may start with a repeat count of 1 to 255: `DC 2I'2,3',I1'4'` is `02 00 03 00 02 00 03 00 04`. `A` with no length is two bytes. asmiigs rejects, with its location, an item it cannot read, rather than skipping it. | ORCAM20 pp. 320, 322 |

### Period after a symbolic parameter (ledger ASM-211)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | One period right after a symbolic parameter name (and its subscript), or `&SYSCNT`, is dropped from the line: `DC &N.C' '` with `&N` = 3 is `DC 3C' '`. A second period stays (`&P..`). | ORCAM20 p. 341; Asm65816 2.1.0 Forml.asm EV1, FSntx.asm END |

### `~` in symbolic variable names (ledger ASM-212)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | A variable name follows the label rule: it starts with a letter, `~` or `_`, and may contain letters, digits, `_` and `~`. `&~LA` and `&Z~Z` are variables in declarations, SET targets, conditions and substitution. Other dialects are unchanged. | ORCAM20 pp. 24-26; Asm65816 2.1.0 Asm.mac ~SETM / ~RESTM |

### An import after a constant in an operand (ledger ASM-213)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M | An operand with a relocatable or imported term is relocatable and takes the two-byte address unless a direct-page, absolute or long override (`<`, `!`, `>`) is written, wherever the term stands: `STA 2+STP` (STP in another segment) is `8D` + EXPR `STP+2`, as `STA STP+2` is. A subtracted import (`2-STP`) is not yet handled. | ORCAM20 p. 309; Asm65816 2.1.0 Asm.mac MOVE4 |

### A label-field ENTRY in the object file (ledger ASM-214)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M and APW | `lab ENTRY` makes lab a global label: a GLOBAL record of type N (`$4E`), private 0, so other assemblies can use it; private 1 only inside a PRIVATE or PRIVDATA segment. | ORCAM20 pp. 326, 332, 345, 494; APW BusyBox objects (European disk 0788, O/UG.ROOT) |
| MPW IIGS | A code label named by ENTRY is a private GLOBAL of type `$4D` (file scope). | ledger ASM-124 (Apple GString.lib) |

### Operand or comment: the column rule (ledger ASM-215)

| Dialect | Rule | Evidence |
|---|---|---|
| ORCA/M and APW | After the op code, text at column 41 or later with two or more blanks before it is the comment; after one blank it is the operand. A TAB moves to the next stop of the ASM65816 tab line (columns 10, 16, 41, then every 8). asmiigs applies this with `--dialect-orca` only; a file voted ORCA without it keeps the tab-count rule (tool_gap). | ORCA/M User's Manual p. 25; Asm65816 2.1.0 Forml.asm SOPRF, FAsmb.asm; shipped SysTabs |
| MPW IIGS | Unchanged (a `;` or the tab-count rule). | ledger ASM-215 |

### AIF and AGO outside a macro (ledger ASM-191)

| Dialect | Open-code branch | Evidence |
|---|---|---|
| ORCA/M | `AIF expr,seq` (taken when the expression is nonzero) and `AGO seq`. `seq` is a sequence symbol: `.name` in column 1 of the target line, which is otherwise a comment. The search covers the source file holding the branch, forward to its end, then backward from the line before the branch; `^name` searches backward only. It never enters a COPY or APPEND file. Not found: "Sequence Symbol Not Found". ACTR counts branches only during a macro expansion. | ORCAM20 p. 343 (sequence symbols, search), pp. 347-348 (ACTR, AGO, AIF; the open-code example "a file which contains the following statements" loops backward with `aif &loop>0,.top` and `aif &loop,^top`), p. 472 ("ACTR Count Exceeded ... during a macro expansion") |
| APW | Same as ORCA/M, with the same `.TOP` loop example. | CPW pp. 6-20, 6-21 |
| MPW IIGS | No AIF or AGO. Outside a macro, `IF condition GOTO label` and `GOTO label` jump only forward, to a label "defined in subsequent statements"; "backward jumps are not allowed outside macros". | MPW30 p. 176. No 6.0.1 MPW file has an open-code AIF or AGO |

asmiigs follows the table by the file's dialect (the ASM-178 vote). In an ORCA/APW file an open-code
AIF or AGO branches as above. A forward target is looked up in the current file first and then
skipped to; a backward target repositions the reader on the target line. In an MPW file AIF and AGO
are located errors. A GOTO whose label never follows is reported at the GOTO, not at end of input.
Before ASM-191 an open-code AIF was honoured only in the form `AIF C:name,.x` (the interface-file
idiom). Every other AIF was ignored, so both arms assembled with exit 0. No 6.0.1 source has such a
line, and the three corpus scopes are byte-identical.

Tool limit (`tool_gap`): the manuals put no bound on open-code branching. asmiigs stops a pass after
65,536 backward branches with an error rather than loop forever. The search re-reads the file, so a
long loop in a large file is slow.

## Macros

ORCA/M (ORCAM20 chapter 20, pp. 335-354): symbolic parameters `&name`, positional and keyword
parameters, subscripts, the attributes `C:` `L:` `S:` `T:`, sequence symbols, and the directives
`ACTR AGO AIF AINPUT AMID ASEARCH GBLA GBLB GBLC GEN LCLA LCLB LCLC MACRO MCOPY MDROP MEND MEXIT MLOAD
MNOTE SETA SETB SETC TRACE`. MPW IIGS macros (`MACRO`/`ENDM`, `&name` parameters, `&SYSLIST`,
`IF`/`GOTO`) are cited from Apple's sources. A macro body is evaluated in the dialect of the file that
defined it (ASM-178/180). A per-feature matrix with checks is the next step.

A macro and a directive with the same name (ledger ASM-188): ORCA/M searches for a macro only
when "an unidentified operation code is encountered" (ORCAM20 p. 334), so in an ORCA/APW file a
macro never replaces one of the 70 ORCA/M directives listed above; a name that is a directive
only in another dialect is unidentified to ORCA, and the macro wins. In an MPW IIGS file a macro
replaces a same-named directive, which Apple's 6.0.1 sources depend on (ASM-25, corpus-evidenced;
no MPW IIGS manual is available, and the MPW 3.0 Assembler Reference states no rule for it). Structural names (`MACRO`, `IF`, `INCLUDE`, `PROC`, `RECORD`, `END`,
...) are never replaced in either dialect.

### MPW macro functions: symbol tables and string conversion (ledger ASM-248, ASM-249, ASM-250)

| Function | MPW 3.0 meaning (MPW30) | asmiigs |
|---|---|---|
| `&FINDSYM(tbl, sym)` | 1 if found, and sets `&SYSVALUE` and `&SYSFLAGS`; 0 if not (p. 156, p. 171) | implemented for `&SYSGLOBAL`, `&SYSLOCAL` and own tables (ASM-248, ASM-249) |
| `&NEWSYMTBL` | a nonzero table ID, at most four tables at once, 0 when none can be made (p. 154) | implemented; IDs count from 1 and reset each pass (the manual gives no numbers) |
| `&ENTERSYM(tbl, sym, value, flags)` | 1 on success, 0 otherwise (p. 155) | implemented; into `&SYSGLOBAL` or `&SYSLOCAL` it defines an absolute EQU (flags 0) or SET (flags 1) |
| `&DELSYMTBL(tbl)` | 1 or 0; never deletes the Assembler's own tables (p. 157) | implemented |
| `&STRTOINT`/`&S2I`, `&INTTOSTR`/`&I2S`, `&LOWCASE`/`&LC`, `&UPCASE`/`&UC` | two names for one function each (pp. 154, 160, 161, 164) | both names accepted (ASM-250) |

The four symbol-table functions are integer (SETA) functions (p. 145), and a SETC operand is a
string expression (p. 157). So in asmiigs `&s SETC &FINDSYM(...)`, with the function alone, is an
error in a macro body and in open code; `&s SETC &INTTOSTR(&FINDSYM(...))` is the string form
(ASM-250). Cases the manual leaves open, such as `&SYSVALUE` read after a `&FINDSYM` that found
nothing or `&ENTERSYM` over a code label, are hard errors that cite the page and ASM-249
(inference_only).

Tool gap (ASM-250, found and not fixed): outside a macro asmiigs keeps no string SET variables, so
in open code `&t SETA &STRTOINT(&s)` gives 0 without a message and `'&s'` is not substituted.

## Rosetta extensions

Rosetta extensions must not change what a cited original-dialect file means.
New capability is additive only. The native Rosetta syntax is proposed
separately (docs/design/ROSETTA_NATIVE_SYNTAX.md). Its open choices are
reserved for the owner.

### INCBIN

INCBIN is a Rosetta extension (added in 2.3.0) and has the same meaning under
the default, ORCA and MPW settings. Its form is INCBIN 'file'[,offset[,length]].
With no length it includes everything from the offset (default 0) to the end of
the file. An explicit length must fit entirely within the file. An offset equal
to the file size is valid and includes nothing. A negative offset or length, an
offset or length expression that overflows 32 bits, an offset beyond the file,
or a length that extends past the end is an error and no object is written.
