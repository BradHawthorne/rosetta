# Complete File Location Map

## Project Context

This is the comprehensive reference for Apple IIgs System 6.0.1
source code.  See
`design/OPENGSOS_MANIFEST.md` for the
authoritative 8-category taxonomy partitioning the 1,415 files into
validation targets (category A, 557 files), support files (category
B, ~186), non-assembly targets requiring their own gates (C/D/E),
and archival material (F/G/H).

The annotation goal is complete documentation for the **557
category-A validation-target files** with **13 dimensions** (4 core
+ 9 extended).  Categories C–E will join the documented set once
target-specific validation gates exist for them.  Categories F/G/H
are archival reference, not validation targets.

**Core:** How, Why, History, Diagrams
**Extended:** Dependencies, Dependents, Hardware, Memory Model, Error Paths, Compatibility, External Refs, Known Issues, Modern Notes

**Three Consumers:** Human reference, AI annotation (romiigs), Toolchain integration (Rosetta)

**Quality Standard:** Academic publication quality. One file at a time, full depth, no shortcuts.

**Key Documents:**
- `design/OPENGSOS_MANIFEST.md` - Authoritative taxonomy (READ FIRST)
- `ANNOTATION_MASTER.md` - Full rules and workflow
- `TASK_ASSIGNMENTS.md` - Multi-agent coordination (in annotated/)
- `COVERAGE_INDEX.md` - Progress tracking (in annotated/)

---

Every source file and where its documentation belongs.

**Total Files:** 1415

---

## Organization Overview

```
ORIGINAL SOURCE (read-only)
docs/source/IIGS.601.SRC_ORIGINAL/{Component}/{file}.asm

       ↓ annotated to

ANNOTATION (How/Why/History/Diagrams)
docs/source/annotated/{Component}/{file}.asm.md

       ↓ summarized in (for ROM-resident files)

ROM REFERENCE (for romiigs)
docs/rom/bank_{XX}/{component}/FUNCTION_MAP.md
```

---

## Phase 1: Critical Infrastructure

**Files:** 9 | **Lines:** 9,268

| # | Original Source | Annotation Location | Bank | Lines |
|---|-----------------|---------------------|------|-------|
| 1.01 | `GSFirmware\Firmware.Equates.aii` | `docs/source/annotated/GSFirmware\Firmware.Equates.aii.md` | $FF | 1488 |
| 1.02 | `GSFirmware\Firmware.macros.aii` | `docs/source/annotated/GSFirmware\Firmware.macros.aii.md` | $FF | 217 |
| 1.03 | `GSToolbox\MM\makefile` | `docs/source/annotated/GSToolbox\MM\makefile.md` | $FC | 24 |
| 1.04 | `GSToolbox\MM\mm.asm` | `docs/source/annotated/GSToolbox\MM\mm.asm.md` | $FC | 5847 |
| 1.05 | `GSToolbox\MM\mm.equates.asm` | `docs/source/annotated/GSToolbox\MM\mm.equates.asm.md` | $FC | 209 |
| 1.06 | `GSToolbox\MM\mm.loader.asm` | `docs/source/annotated/GSToolbox\MM\mm.loader.asm.md` | $FC | 174 |
| 1.07 | `GSToolbox\MM\mm.macros` | `docs/source/annotated/GSToolbox\MM\mm.macros.md` | $FC | 104 |
| 1.08 | `GSToolbox\MM\peeker.asm` | `docs/source/annotated/GSToolbox\MM\peeker.asm.md` | $FC | 753 |
| 1.09 | `GSToolbox\common\common.asm` | `docs/source/annotated/GSToolbox\common\common.asm.md` | $FE | 452 |
## Phase 2: Bank $FF Firmware

**Files:** 58 | **Lines:** 52,174

| # | Original Source | Annotation Location | Bank | Lines |
|---|-----------------|---------------------|------|-------|
| 2.01 | `GSFirmware\AD3.5Driver\AD35.REV.HIST.aii` | `docs/source/annotated/GSFirmware\AD3.5Driver\AD35.REV.HIST.aii.md` | $FF | 52 |
| 2.02 | `GSFirmware\AD3.5Driver\AD35Driver.make` | `docs/source/annotated/GSFirmware\AD3.5Driver\AD35Driver.make.md` | $FF | 19 |
| 2.03 | `GSFirmware\AD3.5Driver\AD35driver.aii` | `docs/source/annotated/GSFirmware\AD3.5Driver\AD35driver.aii.md` | $FF | 61 |
| 2.04 | `GSFirmware\AD3.5Driver\equates.aii` | `docs/source/annotated/GSFirmware\AD3.5Driver\equates.aii.md` | $FF | 436 |
| 2.05 | `GSFirmware\AD3.5Driver\mainline.aii` | `docs/source/annotated/GSFirmware\AD3.5Driver\mainline.aii.md` | $FF | 954 |
| 2.06 | `GSFirmware\AD3.5Driver\read.aii` | `docs/source/annotated/GSFirmware\AD3.5Driver\read.aii.md` | $FF | 797 |
| 2.07 | `GSFirmware\AD3.5Driver\subroutines.aii` | `docs/source/annotated/GSFirmware\AD3.5Driver\subroutines.aii.md` | $FF | 3083 |
| 2.08 | `GSFirmware\AD3.5Driver\write.aii` | `docs/source/annotated/GSFirmware\AD3.5Driver\write.aii.md` | $FF | 643 |
| 2.09 | `GSFirmware\ATALK\ATALK.make` | `docs/source/annotated/GSFirmware\ATALK\ATALK.make.md` | $FF | 13 |
| 2.10 | `GSFirmware\ATALK\PORT7.aii` | `docs/source/annotated/GSFirmware\ATALK\PORT7.aii.md` | $FF | 124 |
| 2.11 | `GSFirmware\Applesoft\APPLESOFT.aii` | `docs/source/annotated/GSFirmware\Applesoft\APPLESOFT.aii.md` | $FF | 6830 |
| 2.12 | `GSFirmware\Applesoft\Applesoft` | `docs/source/annotated/GSFirmware\Applesoft\Applesoft.md` | $FF | 87 |
| 2.13 | `GSFirmware\Applesoft\Applesoft.aii.lst` | `docs/source/annotated/GSFirmware\Applesoft\Applesoft.aii.lst.md` | $FF | 6560 |
| 2.14 | `GSFirmware\Applesoft\Applesoft.make` | `docs/source/annotated/GSFirmware\Applesoft\Applesoft.make.md` | $FF | 13 |
| 2.15 | `GSFirmware\Applesoft\Applesoft.makeout` | `docs/source/annotated/GSFirmware\Applesoft\Applesoft.makeout.md` | $FF | 5 |
| 2.16 | `GSFirmware\Applesoft\Applesoft.obj` | `docs/source/annotated/GSFirmware\Applesoft\Applesoft.obj.md` | $FF | 171 |
| 2.17 | `GSFirmware\Applesoft\Applesoft.rel` | `docs/source/annotated/GSFirmware\Applesoft\Applesoft.rel.md` | $FF | 88 |
| 2.18 | `GSFirmware\BuildFFROM` | `docs/source/annotated/GSFirmware\BuildFFROM.md` | $FF | 111 |
| 2.19 | `GSFirmware\Diagnostics\DIAG.MACROS.aii` | `docs/source/annotated/GSFirmware\Diagnostics\DIAG.MACROS.aii.md` | $FF | 654 |
| 2.20 | `GSFirmware\Diagnostics\DIAG.ROM.SEQ.aii` | `docs/source/annotated/GSFirmware\Diagnostics\DIAG.ROM.SEQ.aii.md` | $FF | 762 |
| 2.21 | `GSFirmware\Diagnostics\DIAG.TESTS.aii` | `docs/source/annotated/GSFirmware\Diagnostics\DIAG.TESTS.aii.md` | $FF | 2114 |
| 2.22 | `GSFirmware\Diagnostics\DIAG.aii` | `docs/source/annotated/GSFirmware\Diagnostics\DIAG.aii.md` | $FF | 109 |
| 2.23 | `GSFirmware\Diagnostics\DOC.TESTS.aii` | `docs/source/annotated/GSFirmware\Diagnostics\DOC.TESTS.aii.md` | $FF | 612 |
| 2.24 | `GSFirmware\Diagnostics\Diagnostics.make` | `docs/source/annotated/GSFirmware\Diagnostics\Diagnostics.make.md` | $FF | 18 |
| 2.25 | `GSFirmware\Monitor\BFUNC.80COL.aii` | `docs/source/annotated/GSFirmware\Monitor\BFUNC.80COL.aii.md` | $FF | 238 |
| 2.26 | `GSFirmware\Monitor\BRAM.INTR071.aii` | `docs/source/annotated/GSFirmware\Monitor\BRAM.INTR071.aii.md` | $FF | 1597 |
| 2.27 | `GSFirmware\Monitor\C3XXCODE.aii` | `docs/source/annotated/GSFirmware\Monitor\C3XXCODE.aii.md` | $FF | 277 |
| 2.28 | `GSFirmware\Monitor\C4XXCODE.aii` | `docs/source/annotated/GSFirmware\Monitor\C4XXCODE.aii.md` | $FF | 259 |
| 2.29 | `GSFirmware\Monitor\COPYRIGHT.VCTRS.aii` | `docs/source/annotated/GSFirmware\Monitor\COPYRIGHT.VCTRS.aii.md` | $FF | 314 |
| 2.30 | `GSFirmware\Monitor\CP.EQUATES.aii` | `docs/source/annotated/GSFirmware\Monitor\CP.EQUATES.aii.md` | $FF | 703 |
| 2.31 | `GSFirmware\Monitor\CP.MAIN.aii` | `docs/source/annotated/GSFirmware\Monitor\CP.MAIN.aii.md` | $FF | 2607 |
| 2.32 | `GSFirmware\Monitor\CP.TABLES.aii` | `docs/source/annotated/GSFirmware\Monitor\CP.TABLES.aii.md` | $FF | 2125 |
| 2.33 | `GSFirmware\Monitor\DEBUG.aii` | `docs/source/annotated/GSFirmware\Monitor\DEBUG.aii.md` | $FF | 1242 |
| 2.34 | `GSFirmware\Monitor\DISASM.MINIASM.aii` | `docs/source/annotated/GSFirmware\Monitor\DISASM.MINIASM.aii.md` | $FF | 1581 |
| 2.35 | `GSFirmware\Monitor\KEYMICRO.CP.RESET.aii` | `docs/source/annotated/GSFirmware\Monitor\KEYMICRO.CP.RESET.aii.md` | $FF | 455 |
| 2.36 | `GSFirmware\Monitor\MISC.MON.aii` | `docs/source/annotated/GSFirmware\Monitor\MISC.MON.aii.md` | $FF | 3433 |
| 2.37 | `GSFirmware\Monitor\MON.DISPATCHER.aii` | `docs/source/annotated/GSFirmware\Monitor\MON.DISPATCHER.aii.md` | $FF | 191 |
| 2.38 | `GSFirmware\Monitor\MOUSE.MISC.aii` | `docs/source/annotated/GSFirmware\Monitor\MOUSE.MISC.aii.md` | $FF | 354 |
| 2.39 | `GSFirmware\Monitor\MOUSE.VAR.aii` | `docs/source/annotated/GSFirmware\Monitor\MOUSE.VAR.aii.md` | $FF | 151 |
| 2.40 | `GSFirmware\Monitor\Monitor.aii` | `docs/source/annotated/GSFirmware\Monitor\Monitor.aii.md` | $FF | 53 |
| 2.41 | `GSFirmware\Monitor\Monitor.make` | `docs/source/annotated/GSFirmware\Monitor\Monitor.make.md` | $FF | 34 |
| 2.42 | `GSFirmware\Monitor\SLOT.ARBITER.aii` | `docs/source/annotated/GSFirmware\Monitor\SLOT.ARBITER.aii.md` | $FF | 608 |
| 2.43 | `GSFirmware\Monitor\SLOT3.C8.CF.aii` | `docs/source/annotated/GSFirmware\Monitor\SLOT3.C8.CF.aii.md` | $FF | 1675 |
| 2.44 | `GSFirmware\Monitor\autostart.aii` | `docs/source/annotated/GSFirmware\Monitor\autostart.aii.md` | $FF | 1849 |
| 2.45 | `GSFirmware\Serial\SERIAL.aii` | `docs/source/annotated/GSFirmware\Serial\SERIAL.aii.md` | $FF | 222 |
| 2.46 | `GSFirmware\Serial\Serial.make` | `docs/source/annotated/GSFirmware\Serial\Serial.make.md` | $FF | 18 |
| 2.47 | `GSFirmware\Serial\equates.aii` | `docs/source/annotated/GSFirmware\Serial\equates.aii.md` | $FF | 319 |
| 2.48 | `GSFirmware\Serial\port1.aii` | `docs/source/annotated/GSFirmware\Serial\port1.aii.md` | $FF | 229 |
| 2.49 | `GSFirmware\Serial\port2.aii` | `docs/source/annotated/GSFirmware\Serial\port2.aii.md` | $FF | 227 |
| 2.50 | `GSFirmware\Serial\serialdrvr.aii` | `docs/source/annotated/GSFirmware\Serial\serialdrvr.aii.md` | $FF | 3560 |
| 2.51 | `GSFirmware\SmartPort\C5XXcode.aii` | `docs/source/annotated/GSFirmware\SmartPort\C5XXcode.aii.md` | $FF | 214 |
| 2.52 | `GSFirmware\SmartPort\C6XXcode.aii` | `docs/source/annotated/GSFirmware\SmartPort\C6XXcode.aii.md` | $FF | 146 |
| 2.53 | `GSFirmware\SmartPort\C6extnsn.aii` | `docs/source/annotated/GSFirmware\SmartPort\C6extnsn.aii.md` | $FF | 67 |
| 2.54 | `GSFirmware\SmartPort\SP.REV.HIST.aii` | `docs/source/annotated/GSFirmware\SmartPort\SP.REV.HIST.aii.md` | $FF | 175 |
| 2.55 | `GSFirmware\SmartPort\SmartPort.aii` | `docs/source/annotated/GSFirmware\SmartPort\SmartPort.aii.md` | $FF | 59 |
| 2.56 | `GSFirmware\SmartPort\SmartPort.make` | `docs/source/annotated/GSFirmware\SmartPort\SmartPort.make.md` | $FF | 18 |
| 2.57 | `GSFirmware\SmartPort\equates.aii` | `docs/source/annotated/GSFirmware\SmartPort\equates.aii.md` | $FF | 350 |
| 2.58 | `GSFirmware\SmartPort\smartdrvr.aii` | `docs/source/annotated/GSFirmware\SmartPort\smartdrvr.aii.md` | $FF | 2508 |
## Phase 3: Bank $FE Core Tools

**Files:** 74 | **Lines:** 90,926

| # | Original Source | Annotation Location | Bank | Lines |
|---|-----------------|---------------------|------|-------|
| 3.01 | `GSToolbox\EVENTS\em.KBDStuff` | `docs/source/annotated/GSToolbox\EVENTS\em.KBDStuff.md` | $FE | 212 |
| 3.02 | `GSToolbox\EVENTS\em.asm` | `docs/source/annotated/GSToolbox\EVENTS\em.asm.md` | $FE | 3068 |
| 3.03 | `GSToolbox\EVENTS\em.loader.asm` | `docs/source/annotated/GSToolbox\EVENTS\em.loader.asm.md` | $FE | 118 |
| 3.04 | `GSToolbox\EVENTS\makefile` | `docs/source/annotated/GSToolbox\EVENTS\makefile.md` | $FE | 32 |
| 3.05 | `GSToolbox\INTMATH\im.asm` | `docs/source/annotated/GSToolbox\INTMATH\im.asm.md` | $FE | 2658 |
| 3.06 | `GSToolbox\MISC.TOOLS\Converter.asm` | `docs/source/annotated/GSToolbox\MISC.TOOLS\Converter.asm.md` | $FE | 315 |
| 3.07 | `GSToolbox\MISC.TOOLS\InterruptState.asm` | `docs/source/annotated/GSToolbox\MISC.TOOLS\InterruptState.asm.md` | $FE | 200 |
| 3.08 | `GSToolbox\MISC.TOOLS\Queue.asm` | `docs/source/annotated/GSToolbox\MISC.TOOLS\Queue.asm.md` | $FE | 430 |
| 3.09 | `GSToolbox\MISC.TOOLS\ROMDataMgr.ASM` | `docs/source/annotated/GSToolbox\MISC.TOOLS\ROMDataMgr.ASM.md` | $FE | 941 |
| 3.10 | `GSToolbox\MISC.TOOLS\makefile` | `docs/source/annotated/GSToolbox\MISC.TOOLS\makefile.md` | $FE | 33 |
| 3.11 | `GSToolbox\MISC.TOOLS\misc.tools.asm` | `docs/source/annotated/GSToolbox\MISC.TOOLS\misc.tools.asm.md` | $FE | 6278 |
| 3.12 | `GSToolbox\MISC.TOOLS\mt.equates.asm` | `docs/source/annotated/GSToolbox\MISC.TOOLS\mt.equates.asm.md` | $FE | 37 |
| 3.13 | `GSToolbox\MISC.TOOLS\mt.loader.asm` | `docs/source/annotated/GSToolbox\MISC.TOOLS\mt.loader.asm.md` | $FE | 102 |
| 3.14 | `GSToolbox\QDAux\MakeFile` | `docs/source/annotated/GSToolbox\QDAux\MakeFile.md` | $FD | 74 |
| 3.15 | `GSToolbox\QDAux\PixelMap2Rgn.aii` | `docs/source/annotated/GSToolbox\QDAux\PixelMap2Rgn.aii.md` | $FD | 1433 |
| 3.16 | `GSToolbox\QDAux\QDAuxEquates.asm` | `docs/source/annotated/GSToolbox\QDAux\QDAuxEquates.asm.md` | $FD | 30 |
| 3.17 | `GSToolbox\QDAux\STRETCH.EQUS` | `docs/source/annotated/GSToolbox\QDAux\STRETCH.EQUS.md` | $FD | 46 |
| 3.18 | `GSToolbox\QDAux\common.asm` | `docs/source/annotated/GSToolbox\QDAux\common.asm.md` | $FD | 141 |
| 3.19 | `GSToolbox\QDAux\copybits.asm` | `docs/source/annotated/GSToolbox\QDAux\copybits.asm.md` | $FD | 2359 |
| 3.20 | `GSToolbox\QDAux\faces.asm` | `docs/source/annotated/GSToolbox\QDAux\faces.asm.md` | $FD | 3184 |
| 3.21 | `GSToolbox\QDAux\icon.asm` | `docs/source/annotated/GSToolbox\QDAux\icon.asm.md` | $FD | 917 |
| 3.22 | `GSToolbox\QDAux\pic.equs` | `docs/source/annotated/GSToolbox\QDAux\pic.equs.md` | $FD | 42 |
| 3.23 | `GSToolbox\QDAux\pics.asm` | `docs/source/annotated/GSToolbox\QDAux\pics.asm.md` | $FD | 4371 |
| 3.24 | `GSToolbox\QDAux\pixel.asm` | `docs/source/annotated/GSToolbox\QDAux\pixel.asm.md` | $FD | 858 |
| 3.25 | `GSToolbox\QDAux\play.equs` | `docs/source/annotated/GSToolbox\QDAux\play.equs.md` | $FD | 33 |
| 3.26 | `GSToolbox\QDAux\qdaux.asm` | `docs/source/annotated/GSToolbox\QDAux\qdaux.asm.md` | $FD | 3872 |
| 3.27 | `GSToolbox\QDAux\seedfill.asm` | `docs/source/annotated/GSToolbox\QDAux\seedfill.asm.md` | $FD | 2598 |
| 3.28 | `GSToolbox\QDAux\slabs.asm` | `docs/source/annotated/GSToolbox\QDAux\slabs.asm.md` | $FD | 1297 |
| 3.29 | `GSToolbox\QDAux\special.macros` | `docs/source/annotated/GSToolbox\QDAux\special.macros.md` | $FD | 106 |
| 3.30 | `GSToolbox\QDAux\special.slabs.asm` | `docs/source/annotated/GSToolbox\QDAux\special.slabs.asm.md` | $FD | 1013 |
| 3.31 | `GSToolbox\QDAux\text.asm` | `docs/source/annotated/GSToolbox\QDAux\text.asm.md` | $FD | 979 |
| 3.32 | `GSToolbox\QD\CallTable.asm` | `docs/source/annotated/GSToolbox\QD\CallTable.asm.md` | $FE | 302 |
| 3.33 | `GSToolbox\QD\FastFontCache` | `docs/source/annotated/GSToolbox\QD\FastFontCache.md` | $FE | 526 |
| 3.34 | `GSToolbox\QD\QDAlone\makefile` | `docs/source/annotated/GSToolbox\QD\QDAlone\makefile.md` | $FE | 9 |
| 3.35 | `GSToolbox\QD\QDAlone\qd.loader.asm` | `docs/source/annotated/GSToolbox\QD\QDAlone\qd.loader.asm.md` | $FE | 200 |
| 3.36 | `GSToolbox\QD\QDAlone\strip.asm` | `docs/source/annotated/GSToolbox\QD\QDAlone\strip.asm.md` | $FE | 505 |
| 3.37 | `GSToolbox\QD\QDEquates\CORE.GLOBALS1` | `docs/source/annotated/GSToolbox\QD\QDEquates\CORE.GLOBALS1.md` | $FE | 84 |
| 3.38 | `GSToolbox\QD\QDEquates\CORE.GLOBALS2` | `docs/source/annotated/GSToolbox\QD\QDEquates\CORE.GLOBALS2.md` | $FE | 33 |
| 3.39 | `GSToolbox\QD\QDEquates\FONTEQUS` | `docs/source/annotated/GSToolbox\QD\QDEquates\FONTEQUS.md` | $FE | 24 |
| 3.40 | `GSToolbox\QD\QDEquates\LINE.EQUS` | `docs/source/annotated/GSToolbox\QD\QDEquates\LINE.EQUS.md` | $FE | 7 |
| 3.41 | `GSToolbox\QD\QDEquates\RECT.EQUS` | `docs/source/annotated/GSToolbox\QD\QDEquates\RECT.EQUS.md` | $FE | 12 |
| 3.42 | `GSToolbox\QD\QDEquates\REGION.EQUS` | `docs/source/annotated/GSToolbox\QD\QDEquates\REGION.EQUS.md` | $FE | 133 |
| 3.43 | `GSToolbox\QD\QDEquates\SLAB.EQUS` | `docs/source/annotated/GSToolbox\QD\QDEquates\SLAB.EQUS.md` | $FE | 13 |
| 3.44 | `GSToolbox\QD\QDEquates\SLICE.EQUS` | `docs/source/annotated/GSToolbox\QD\QDEquates\SLICE.EQUS.md` | $FE | 42 |
| 3.45 | `GSToolbox\QD\QDEquates\TEXTEQUATES` | `docs/source/annotated/GSToolbox\QD\QDEquates\TEXTEQUATES.md` | $FE | 410 |
| 3.46 | `GSToolbox\QD\QDEquates\conics.equs` | `docs/source/annotated/GSToolbox\QD\QDEquates\conics.equs.md` | $FE | 78 |
| 3.47 | `GSToolbox\QD\QDEquates\qd.data.asm` | `docs/source/annotated/GSToolbox\QD\QDEquates\qd.data.asm.md` | $FE | 416 |
| 3.48 | `GSToolbox\QD\QDEquates\rgndefs.equs` | `docs/source/annotated/GSToolbox\QD\QDEquates\rgndefs.equs.md` | $FE | 184 |
| 3.49 | `GSToolbox\QD\clipping.asm` | `docs/source/annotated/GSToolbox\QD\clipping.asm.md` | $FE | 190 |
| 3.50 | `GSToolbox\QD\conics.asm` | `docs/source/annotated/GSToolbox\QD\conics.asm.md` | $FE | 2520 |
| 3.51 | `GSToolbox\QD\cursor.asm` | `docs/source/annotated/GSToolbox\QD\cursor.asm.md` | $FE | 2453 |
| 3.52 | `GSToolbox\QD\env.asm` | `docs/source/annotated/GSToolbox\QD\env.asm.md` | $FE | 3987 |
| 3.53 | `GSToolbox\QD\font.asm` | `docs/source/annotated/GSToolbox\QD\font.asm.md` | $FE | 649 |
| 3.54 | `GSToolbox\QD\init.asm` | `docs/source/annotated/GSToolbox\QD\init.asm.md` | $FE | 1903 |
| 3.55 | `GSToolbox\QD\lines.asm` | `docs/source/annotated/GSToolbox\QD\lines.asm.md` | $FE | 1168 |
| 3.56 | `GSToolbox\QD\makefile` | `docs/source/annotated/GSToolbox\QD\makefile.md` | $FE | 85 |
| 3.57 | `GSToolbox\QD\pixelmaps.asm` | `docs/source/annotated/GSToolbox\QD\pixelmaps.asm.md` | $FE | 1971 |
| 3.58 | `GSToolbox\QD\polys.asm` | `docs/source/annotated/GSToolbox\QD\polys.asm.md` | $FE | 1354 |
| 3.59 | `GSToolbox\QD\rects.asm` | `docs/source/annotated/GSToolbox\QD\rects.asm.md` | $FE | 1984 |
| 3.60 | `GSToolbox\QD\regions.asm` | `docs/source/annotated/GSToolbox\QD\regions.asm.md` | $FE | 3946 |
| 3.61 | `GSToolbox\QD\rgndefs.asm` | `docs/source/annotated/GSToolbox\QD\rgndefs.asm.md` | $FE | 3555 |
| 3.62 | `GSToolbox\QD\shifts.asm` | `docs/source/annotated/GSToolbox\QD\shifts.asm.md` | $FE | 364 |
| 3.63 | `GSToolbox\QD\slabs.asm` | `docs/source/annotated/GSToolbox\QD\slabs.asm.md` | $FE | 1585 |
| 3.64 | `GSToolbox\QD\slices.asm` | `docs/source/annotated/GSToolbox\QD\slices.asm.md` | $FE | 2210 |
| 3.65 | `GSToolbox\QD\text.asm` | `docs/source/annotated/GSToolbox\QD\text.asm.md` | $FE | 7525 |
| 3.66 | `GSToolbox\QD\utils.asm` | `docs/source/annotated/GSToolbox\QD\utils.asm.md` | $FE | 1200 |
| 3.67 | `GSToolbox\TEXT.TOOLS\text.tools.asm` | `docs/source/annotated/GSToolbox\TEXT.TOOLS\text.tools.asm.md` | $FE | 2173 |
| 3.68 | `GSToolbox\desk\CDACalls.asm` | `docs/source/annotated/GSToolbox\desk\CDACalls.asm.md` | $FE | 1380 |
| 3.69 | `GSToolbox\desk\CDAMenu.asm` | `docs/source/annotated/GSToolbox\desk\CDAMenu.asm.md` | $FE | 2231 |
| 3.70 | `GSToolbox\desk\Desk.Equates.asm` | `docs/source/annotated/GSToolbox\desk\Desk.Equates.asm.md` | $FE | 270 |
| 3.71 | `GSToolbox\desk\NDACalls.asm` | `docs/source/annotated/GSToolbox\desk\NDACalls.asm.md` | $FE | 4290 |
| 3.72 | `GSToolbox\desk\desk.asm` | `docs/source/annotated/GSToolbox\desk\desk.asm.md` | $FE | 1038 |
| 3.73 | `GSToolbox\desk\desk.loader.asm` | `docs/source/annotated/GSToolbox\desk\desk.loader.asm.md` | $FE | 111 |
| 3.74 | `GSToolbox\desk\makefile` | `docs/source/annotated/GSToolbox\desk\makefile.md` | $FE | 29 |
## Phase 4: Bank $FD UI Managers

**Files:** 86 | **Lines:** 108,417

| # | Original Source | Annotation Location | Bank | Lines |
|---|-----------------|---------------------|------|-------|
| 4.01 | `GSToolbox\ControlMgr\ControlMgr.asm` | `docs/source/annotated/GSToolbox\ControlMgr\ControlMgr.asm.md` | $FD | 7047 |
| 4.02 | `GSToolbox\ControlMgr\CtlCustomEqus.asm` | `docs/source/annotated/GSToolbox\ControlMgr\CtlCustomEqus.asm.md` | $FD | 499 |
| 4.03 | `GSToolbox\ControlMgr\CtlPatch.asm` | `docs/source/annotated/GSToolbox\ControlMgr\CtlPatch.asm.md` | $FD | 75 |
| 4.04 | `GSToolbox\ControlMgr\DummyDrag.asm` | `docs/source/annotated/GSToolbox\ControlMgr\DummyDrag.asm.md` | $FD | 15 |
| 4.05 | `GSToolbox\ControlMgr\NewControl2.asm` | `docs/source/annotated/GSToolbox\ControlMgr\NewControl2.asm.md` | $FD | 713 |
| 4.06 | `GSToolbox\ControlMgr\PicProc.asm` | `docs/source/annotated/GSToolbox\ControlMgr\PicProc.asm.md` | $FD | 628 |
| 4.07 | `GSToolbox\ControlMgr\StatTextProc.asm` | `docs/source/annotated/GSToolbox\ControlMgr\StatTextProc.asm.md` | $FD | 1082 |
| 4.08 | `GSToolbox\ControlMgr\SuperControl.asm` | `docs/source/annotated/GSToolbox\ControlMgr\SuperControl.asm.md` | $FD | 1300 |
| 4.09 | `GSToolbox\ControlMgr\SuperEquates.asm` | `docs/source/annotated/GSToolbox\ControlMgr\SuperEquates.asm.md` | $FD | 413 |
| 4.10 | `GSToolbox\ControlMgr\cm.loader.asm` | `docs/source/annotated/GSToolbox\ControlMgr\cm.loader.asm.md` | $FD | 117 |
| 4.11 | `GSToolbox\ControlMgr\defprocs.asm` | `docs/source/annotated/GSToolbox\ControlMgr\defprocs.asm.md` | $FD | 3435 |
| 4.12 | `GSToolbox\ControlMgr\equates.asm` | `docs/source/annotated/GSToolbox\ControlMgr\equates.asm.md` | $FD | 372 |
| 4.13 | `GSToolbox\ControlMgr\makefile` | `docs/source/annotated/GSToolbox\ControlMgr\makefile.md` | $FD | 77 |
| 4.14 | `GSToolbox\ControlMgr\map` | `docs/source/annotated/GSToolbox\ControlMgr\map.md` | $FD | 174 |
| 4.15 | `GSToolbox\ControlMgr\special.macros` | `docs/source/annotated/GSToolbox\ControlMgr\special.macros.md` | $FD | 445 |
| 4.16 | `GSToolbox\DialogMgr\MakeFile` | `docs/source/annotated/GSToolbox\DialogMgr\MakeFile.md` | $FC | 11 |
| 4.17 | `GSToolbox\DialogMgr\dialog.asm` | `docs/source/annotated/GSToolbox\DialogMgr\dialog.asm.md` | $FC | 9446 |
| 4.18 | `GSToolbox\DialogMgr\special.macros` | `docs/source/annotated/GSToolbox\DialogMgr\special.macros.md` | $FC | 200 |
| 4.19 | `GSToolbox\MenuMgr\Makefile` | `docs/source/annotated/GSToolbox\MenuMgr\Makefile.md` | $FD | 31 |
| 4.20 | `GSToolbox\MenuMgr\MenuEquates.asm` | `docs/source/annotated/GSToolbox\MenuMgr\MenuEquates.asm.md` | $FD | 425 |
| 4.21 | `GSToolbox\MenuMgr\menu.loader.asm` | `docs/source/annotated/GSToolbox\MenuMgr\menu.loader.asm.md` | $FD | 118 |
| 4.22 | `GSToolbox\MenuMgr\menumgr.asm` | `docs/source/annotated/GSToolbox\MenuMgr\menumgr.asm.md` | $FD | 12683 |
| 4.23 | `GSToolbox\MenuMgr\popupproc.asm` | `docs/source/annotated/GSToolbox\MenuMgr\popupproc.asm.md` | $FD | 2768 |
| 4.24 | `GSToolbox\MenuMgr\wcm.asm` | `docs/source/annotated/GSToolbox\MenuMgr\wcm.asm.md` | $FD | 312 |
| 4.25 | `GSToolbox\NoteSeq\chng.his.aii` | `docs/source/annotated/GSToolbox\NoteSeq\chng.his.aii.md` | $FD | 203 |
| 4.26 | `GSToolbox\NoteSeq\data.aii` | `docs/source/annotated/GSToolbox\NoteSeq\data.aii.md` | $FD | 52 |
| 4.27 | `GSToolbox\NoteSeq\dirpage.aii` | `docs/source/annotated/GSToolbox\NoteSeq\dirpage.aii.md` | $FD | 134 |
| 4.28 | `GSToolbox\NoteSeq\makefile` | `docs/source/annotated/GSToolbox\NoteSeq\makefile.md` | $FD | 45 |
| 4.29 | `GSToolbox\NoteSeq\tool.aii` | `docs/source/annotated/GSToolbox\NoteSeq\tool.aii.md` | $FD | 4056 |
| 4.30 | `GSToolbox\NoteSynth\Note.Exec.aii` | `docs/source/annotated/GSToolbox\NoteSynth\Note.Exec.aii.md` | $FD | 502 |
| 4.31 | `GSToolbox\NoteSynth\Note.Macros` | `docs/source/annotated/GSToolbox\NoteSynth\Note.Macros.md` | $FD | 35 |
| 4.32 | `GSToolbox\NoteSynth\Note.aii` | `docs/source/annotated/GSToolbox\NoteSynth\Note.aii.md` | $FD | 30 |
| 4.33 | `GSToolbox\NoteSynth\NoteOff.aii` | `docs/source/annotated/GSToolbox\NoteSynth\NoteOff.aii.md` | $FD | 268 |
| 4.34 | `GSToolbox\NoteSynth\NoteOn.aii` | `docs/source/annotated/GSToolbox\NoteSynth\NoteOn.aii.md` | $FD | 444 |
| 4.35 | `GSToolbox\NoteSynth\Tables.aii` | `docs/source/annotated/GSToolbox\NoteSynth\Tables.aii.md` | $FD | 248 |
| 4.36 | `GSToolbox\NoteSynth\Update.aii` | `docs/source/annotated/GSToolbox\NoteSynth\Update.aii.md` | $FD | 622 |
| 4.37 | `GSToolbox\NoteSynth\alloc.aii` | `docs/source/annotated/GSToolbox\NoteSynth\alloc.aii.md` | $FD | 299 |
| 4.38 | `GSToolbox\NoteSynth\chng.his` | `docs/source/annotated/GSToolbox\NoteSynth\chng.his.md` | $FD | 24 |
| 4.39 | `GSToolbox\NoteSynth\freq.aii` | `docs/source/annotated/GSToolbox\NoteSynth\freq.aii.md` | $FD | 269 |
| 4.40 | `GSToolbox\NoteSynth\gcb.aii` | `docs/source/annotated/GSToolbox\NoteSynth\gcb.aii.md` | $FD | 20 |
| 4.41 | `GSToolbox\NoteSynth\makefile` | `docs/source/annotated/GSToolbox\NoteSynth\makefile.md` | $FD | 80 |
| 4.42 | `GSToolbox\NoteSynth\ns.equ` | `docs/source/annotated/GSToolbox\NoteSynth\ns.equ.md` | $FD | 121 |
| 4.43 | `GSToolbox\TextEdit\GenerateDump` | `docs/source/annotated/GSToolbox\TextEdit\GenerateDump.md` | $FD | 19 |
| 4.44 | `GSToolbox\TextEdit\GlobalEquates` | `docs/source/annotated/GSToolbox\TextEdit\GlobalEquates.md` | $FD | 343 |
| 4.45 | `GSToolbox\TextEdit\GlobalFormats` | `docs/source/annotated/GSToolbox\TextEdit\GlobalFormats.md` | $FD | 148 |
| 4.46 | `GSToolbox\TextEdit\GlobalIncludes` | `docs/source/annotated/GSToolbox\TextEdit\GlobalIncludes.md` | $FD | 29 |
| 4.47 | `GSToolbox\TextEdit\GlobalRecords` | `docs/source/annotated/GSToolbox\TextEdit\GlobalRecords.md` | $FD | 256 |
| 4.48 | `GSToolbox\TextEdit\GlobalVars` | `docs/source/annotated/GSToolbox\TextEdit\GlobalVars.md` | $FD | 260 |
| 4.49 | `GSToolbox\TextEdit\Include.Symbols` | `docs/source/annotated/GSToolbox\TextEdit\Include.Symbols.md` | $FD | 900 |
| 4.50 | `GSToolbox\TextEdit\MakeFile` | `docs/source/annotated/GSToolbox\TextEdit\MakeFile.md` | $FD | 83 |
| 4.51 | `GSToolbox\TextEdit\TextEdit.macros` | `docs/source/annotated/GSToolbox\TextEdit\TextEdit.macros.md` | $FD | 583 |
| 4.52 | `GSToolbox\TextEdit\Tool.Records` | `docs/source/annotated/GSToolbox\TextEdit\Tool.Records.md` | $FD | 234 |
| 4.53 | `GSToolbox\TextEdit\block.aii` | `docs/source/annotated/GSToolbox\TextEdit\block.aii.md` | $FD | 892 |
| 4.54 | `GSToolbox\TextEdit\debug.aii` | `docs/source/annotated/GSToolbox\TextEdit\debug.aii.md` | $FD | 573 |
| 4.55 | `GSToolbox\TextEdit\debug.macros` | `docs/source/annotated/GSToolbox\TextEdit\debug.macros.md` | $FD | 26 |
| 4.56 | `GSToolbox\TextEdit\defproc.aii` | `docs/source/annotated/GSToolbox\TextEdit\defproc.aii.md` | $FD | 1932 |
| 4.57 | `GSToolbox\TextEdit\draw.aii` | `docs/source/annotated/GSToolbox\TextEdit\draw.aii.md` | $FD | 1007 |
| 4.58 | `GSToolbox\TextEdit\entry.aii` | `docs/source/annotated/GSToolbox\TextEdit\entry.aii.md` | $FD | 335 |
| 4.59 | `GSToolbox\TextEdit\extra.asm` | `docs/source/annotated/GSToolbox\TextEdit\extra.asm.md` | $FD | 5496 |
| 4.60 | `GSToolbox\TextEdit\fastdraw.aii` | `docs/source/annotated/GSToolbox\TextEdit\fastdraw.aii.md` | $FD | 1771 |
| 4.61 | `GSToolbox\TextEdit\format.aii` | `docs/source/annotated/GSToolbox\TextEdit\format.aii.md` | $FD | 386 |
| 4.62 | `GSToolbox\TextEdit\highlevel.aii` | `docs/source/annotated/GSToolbox\TextEdit\highlevel.aii.md` | $FD | 3179 |
| 4.63 | `GSToolbox\TextEdit\idle.aii` | `docs/source/annotated/GSToolbox\TextEdit\idle.aii.md` | $FD | 154 |
| 4.64 | `GSToolbox\TextEdit\key.aii` | `docs/source/annotated/GSToolbox\TextEdit\key.aii.md` | $FD | 1198 |
| 4.65 | `GSToolbox\TextEdit\measure.aii` | `docs/source/annotated/GSToolbox\TextEdit\measure.aii.md` | $FD | 913 |
| 4.66 | `GSToolbox\TextEdit\memory.aii` | `docs/source/annotated/GSToolbox\TextEdit\memory.aii.md` | $FD | 432 |
| 4.67 | `GSToolbox\TextEdit\misc.aii` | `docs/source/annotated/GSToolbox\TextEdit\misc.aii.md` | $FD | 31 |
| 4.68 | `GSToolbox\TextEdit\record.aii` | `docs/source/annotated/GSToolbox\TextEdit\record.aii.md` | $FD | 612 |
| 4.69 | `GSToolbox\TextEdit\scrap.aii` | `docs/source/annotated/GSToolbox\TextEdit\scrap.aii.md` | $FD | 544 |
| 4.70 | `GSToolbox\TextEdit\scroll.aii` | `docs/source/annotated/GSToolbox\TextEdit\scroll.aii.md` | $FD | 754 |
| 4.71 | `GSToolbox\TextEdit\selection.aii` | `docs/source/annotated/GSToolbox\TextEdit\selection.aii.md` | $FD | 1103 |
| 4.72 | `GSToolbox\TextEdit\super.aii` | `docs/source/annotated/GSToolbox\TextEdit\super.aii.md` | $FD | 2156 |
| 4.73 | `GSToolbox\TextEdit\superinterface.aii` | `docs/source/annotated/GSToolbox\TextEdit\superinterface.aii.md` | $FD | 31 |
| 4.74 | `GSToolbox\TextEdit\templates` | `docs/source/annotated/GSToolbox\TextEdit\templates.md` | $FD | 742 |
| 4.75 | `GSToolbox\TextEdit\text.aii` | `docs/source/annotated/GSToolbox\TextEdit\text.aii.md` | $FD | 3159 |
| 4.76 | `GSToolbox\TextEdit\width.aii` | `docs/source/annotated/GSToolbox\TextEdit\width.aii.md` | $FD | 340 |
| 4.77 | `GSToolbox\TextEdit\wrap.aii` | `docs/source/annotated/GSToolbox\TextEdit\wrap.aii.md` | $FD | 879 |
| 4.78 | `GSToolbox\WindMgr\NewCalls.asm` | `docs/source/annotated/GSToolbox\WindMgr\NewCalls.asm.md` | $FD | 6942 |
| 4.79 | `GSToolbox\WindMgr\WCtlDef.asm` | `docs/source/annotated/GSToolbox\WindMgr\WCtlDef.asm.md` | $FD | 2297 |
| 4.80 | `GSToolbox\WindMgr\WDefProc.asm` | `docs/source/annotated/GSToolbox\WindMgr\WDefProc.asm.md` | $FD | 4706 |
| 4.81 | `GSToolbox\WindMgr\WMPatch.asm` | `docs/source/annotated/GSToolbox\WindMgr\WMPatch.asm.md` | $FD | 81 |
| 4.82 | `GSToolbox\WindMgr\WindMgrEquates.asm` | `docs/source/annotated/GSToolbox\WindMgr\WindMgrEquates.asm.md` | $FD | 503 |
| 4.83 | `GSToolbox\WindMgr\makefile` | `docs/source/annotated/GSToolbox\WindMgr\makefile.md` | $FD | 52 |
| 4.84 | `GSToolbox\WindMgr\task.asm` | `docs/source/annotated/GSToolbox\WindMgr\task.asm.md` | $FD | 2136 |
| 4.85 | `GSToolbox\WindMgr\windmgr.asm` | `docs/source/annotated/GSToolbox\WindMgr\windmgr.asm.md` | $FD | 10244 |
| 4.86 | `GSToolbox\WindMgr\wm.loader.asm` | `docs/source/annotated/GSToolbox\WindMgr\wm.loader.asm.md` | $FD | 118 |
## Phase 5: Bank $FC System Managers

**Files:** 53 | **Lines:** 61,467

| # | Original Source | Annotation Location | Bank | Lines |
|---|-----------------|---------------------|------|-------|
| 5.01 | `GSToolbox\ADB\adb.asm` | `docs/source/annotated/GSToolbox\ADB\adb.asm.md` | $FC | 1747 |
| 5.02 | `GSToolbox\FontMgr\SOMEFMEQUS` | `docs/source/annotated/GSToolbox\FontMgr\SOMEFMEQUS.md` | $FC | 33 |
| 5.03 | `GSToolbox\FontMgr\common.asm` | `docs/source/annotated/GSToolbox\FontMgr\common.asm.md` | $FC | 133 |
| 5.04 | `GSToolbox\FontMgr\fm.asm` | `docs/source/annotated/GSToolbox\FontMgr\fm.asm.md` | $FC | 8449 |
| 5.05 | `GSToolbox\FontMgr\makefile` | `docs/source/annotated/GSToolbox\FontMgr\makefile.md` | $FC | 25 |
| 5.06 | `GSToolbox\FontMgr\scale.asm` | `docs/source/annotated/GSToolbox\FontMgr\scale.asm.md` | $FC | 3186 |
| 5.07 | `GSToolbox\FontMgr\special.macros` | `docs/source/annotated/GSToolbox\FontMgr\special.macros.md` | $FC | 31 |
| 5.08 | `GSToolbox\LineEdit\LineEditEquates.asm` | `docs/source/annotated/GSToolbox\LineEdit\LineEditEquates.asm.md` | $FC | 105 |
| 5.09 | `GSToolbox\LineEdit\common.asm` | `docs/source/annotated/GSToolbox\LineEdit\common.asm.md` | $FC | 131 |
| 5.10 | `GSToolbox\LineEdit\le.asm` | `docs/source/annotated/GSToolbox\LineEdit\le.asm.md` | $FC | 5578 |
| 5.11 | `GSToolbox\LineEdit\le.loader.asm` | `docs/source/annotated/GSToolbox\LineEdit\le.loader.asm.md` | $FC | 118 |
| 5.12 | `GSToolbox\LineEdit\lineeditproc.asm` | `docs/source/annotated/GSToolbox\LineEdit\lineeditproc.asm.md` | $FC | 1531 |
| 5.13 | `GSToolbox\LineEdit\makefile` | `docs/source/annotated/GSToolbox\LineEdit\makefile.md` | $FC | 40 |
| 5.14 | `GSToolbox\LineEdit\special.macros` | `docs/source/annotated/GSToolbox\LineEdit\special.macros.md` | $FC | 19 |
| 5.15 | `GSToolbox\ListMgr\ListEquates.asm` | `docs/source/annotated/GSToolbox\ListMgr\ListEquates.asm.md` | $FC | 259 |
| 5.16 | `GSToolbox\ListMgr\listmgr.asm` | `docs/source/annotated/GSToolbox\ListMgr\listmgr.asm.md` | $FC | 6759 |
| 5.17 | `GSToolbox\ListMgr\lm.loader.asm` | `docs/source/annotated/GSToolbox\ListMgr\lm.loader.asm.md` | $FC | 117 |
| 5.18 | `GSToolbox\ListMgr\makefile` | `docs/source/annotated/GSToolbox\ListMgr\makefile.md` | $FC | 19 |
| 5.19 | `GSToolbox\PrintMgr\PrintMgr.equ` | `docs/source/annotated/GSToolbox\PrintMgr\PrintMgr.equ.md` | $FD | 138 |
| 5.20 | `GSToolbox\PrintMgr\dialogdata.asm` | `docs/source/annotated/GSToolbox\PrintMgr\dialogdata.asm.md` | $FD | 91 |
| 5.21 | `GSToolbox\PrintMgr\makefile` | `docs/source/annotated/GSToolbox\PrintMgr\makefile.md` | $FD | 20 |
| 5.22 | `GSToolbox\PrintMgr\prchooser.asm` | `docs/source/annotated/GSToolbox\PrintMgr\prchooser.asm.md` | $FD | 2165 |
| 5.23 | `GSToolbox\PrintMgr\printmgr.asm` | `docs/source/annotated/GSToolbox\PrintMgr\printmgr.asm.md` | $FD | 3634 |
| 5.24 | `GSToolbox\PrintMgr\special.macros` | `docs/source/annotated/GSToolbox\PrintMgr\special.macros.md` | $FD | 101 |
| 5.25 | `GSToolbox\PrintMgr\vars` | `docs/source/annotated/GSToolbox\PrintMgr\vars.md` | $FD | 94 |
| 5.26 | `GSToolbox\SANE\elems.asm` | `docs/source/annotated/GSToolbox\SANE\elems.asm.md` | $FC | 3644 |
| 5.27 | `GSToolbox\SANE\elems.macros` | `docs/source/annotated/GSToolbox\SANE\elems.macros.md` | $FC | 251 |
| 5.28 | `GSToolbox\SANE\sane.asm` | `docs/source/annotated/GSToolbox\SANE\sane.asm.md` | $FC | 4179 |
| 5.29 | `GSToolbox\SANE\sane.macros` | `docs/source/annotated/GSToolbox\SANE\sane.macros.md` | $FC | 54 |
| 5.30 | `GSToolbox\Scheduler\scheduler.asm` | `docs/source/annotated/GSToolbox\Scheduler\scheduler.asm.md` | $FC | 362 |
| 5.31 | `GSToolbox\Scrap\common.asm` | `docs/source/annotated/GSToolbox\Scrap\common.asm.md` | $FC | 120 |
| 5.32 | `GSToolbox\Scrap\makefile` | `docs/source/annotated/GSToolbox\Scrap\makefile.md` | $FC | 15 |
| 5.33 | `GSToolbox\Scrap\scrap.asm` | `docs/source/annotated/GSToolbox\Scrap\scrap.asm.md` | $FC | 3946 |
| 5.34 | `GSToolbox\Scrap\special.macros` | `docs/source/annotated/GSToolbox\Scrap\special.macros.md` | $FC | 63 |
| 5.35 | `GSToolbox\Sound\EndCall.aii` | `docs/source/annotated/GSToolbox\Sound\EndCall.aii.md` | $FC | 64 |
| 5.36 | `GSToolbox\Sound\SOUND.AII` | `docs/source/annotated/GSToolbox\Sound\SOUND.AII.md` | $FC | 1056 |
| 5.37 | `GSToolbox\Sound\ServeGen.aii` | `docs/source/annotated/GSToolbox\Sound\ServeGen.aii.md` | $FC | 271 |
| 5.38 | `GSToolbox\Sound\SetGCB.aii` | `docs/source/annotated/GSToolbox\Sound\SetGCB.aii.md` | $FC | 362 |
| 5.39 | `GSToolbox\Sound\SetUpDOC.aii` | `docs/source/annotated/GSToolbox\Sound\SetUpDOC.aii.md` | $FC | 173 |
| 5.40 | `GSToolbox\Sound\Snd.Equ.aii` | `docs/source/annotated/GSToolbox\Sound\Snd.Equ.aii.md` | $FC | 324 |
| 5.41 | `GSToolbox\Sound\StartPlaying.aii` | `docs/source/annotated/GSToolbox\Sound\StartPlaying.aii.md` | $FC | 116 |
| 5.42 | `GSToolbox\Sound\StartSound.aii` | `docs/source/annotated/GSToolbox\Sound\StartSound.aii.md` | $FC | 193 |
| 5.43 | `GSToolbox\Sound\StartUP.aii` | `docs/source/annotated/GSToolbox\Sound\StartUP.aii.md` | $FC | 112 |
| 5.44 | `GSToolbox\Sound\fsynth_irq.aii` | `docs/source/annotated/GSToolbox\Sound\fsynth_irq.aii.md` | $FC | 77 |
| 5.45 | `GSToolbox\Sound\stopsound.aii` | `docs/source/annotated/GSToolbox\Sound\stopsound.aii.md` | $FC | 155 |
| 5.46 | `GSToolbox\Sound\tables.aii` | `docs/source/annotated/GSToolbox\Sound\tables.aii.md` | $FC | 79 |
| 5.47 | `GSToolbox\StdFile\Dialogs.aii` | `docs/source/annotated/GSToolbox\StdFile\Dialogs.aii.md` | $FD | 566 |
| 5.48 | `GSToolbox\StdFile\GlobalEqu.aii` | `docs/source/annotated/GSToolbox\StdFile\GlobalEqu.aii.md` | $FD | 335 |
| 5.49 | `GSToolbox\StdFile\custompopup.aii` | `docs/source/annotated/GSToolbox\StdFile\custompopup.aii.md` | $FD | 757 |
| 5.50 | `GSToolbox\StdFile\dave.macros` | `docs/source/annotated/GSToolbox\StdFile\dave.macros.md` | $FD | 469 |
| 5.51 | `GSToolbox\StdFile\makefile` | `docs/source/annotated/GSToolbox\StdFile\makefile.md` | $FD | 27 |
| 5.52 | `GSToolbox\StdFile\sf.asm` | `docs/source/annotated/GSToolbox\StdFile\sf.asm.md` | $FD | 8859 |
| 5.53 | `GSToolbox\StdFile\sfmain.asm` | `docs/source/annotated/GSToolbox\StdFile\sfmain.asm.md` | $FD | 315 |
## Phase 6: Additional Toolbox

**Files:** 243 | **Lines:** 219,876

| # | Original Source | Annotation Location | Bank | Lines |
|---|-----------------|---------------------|------|-------|
| 6.01 | `GSToolbox\ACE\ACE Rel Notes v 1.1` | `docs/source/annotated/GSToolbox\ACE\ACE Rel Notes v 1.1.md` | $FD | 103 |
| 6.02 | `GSToolbox\ACE\ACE v1.1` | `docs/source/annotated/GSToolbox\ACE\ACE v1.1.md` | $FD | 422 |
| 6.03 | `GSToolbox\ACE\E16.ACE` | `docs/source/annotated/GSToolbox\ACE\E16.ACE.md` | $FD | 20 |
| 6.04 | `GSToolbox\ACE\M16.ACE` | `docs/source/annotated/GSToolbox\ACE\M16.ACE.md` | $FD | 79 |
| 6.05 | `GSToolbox\ACE\Release Notes.ACE` | `docs/source/annotated/GSToolbox\ACE\Release Notes.ACE.md` | $FD | 31 |
| 6.06 | `GSToolbox\ACE\ace.asm` | `docs/source/annotated/GSToolbox\ACE\ace.asm.md` | $FD | 2167 |
| 6.07 | `GSToolbox\ACE\makefile` | `docs/source/annotated/GSToolbox\ACE\makefile.md` | $FD | 7 |
| 6.08 | `GSToolbox\Animation\Glib.aii` | `docs/source/annotated/GSToolbox\Animation\Glib.aii.md` | $FD | 3692 |
| 6.09 | `GSToolbox\Animation\IOLib.Aii` | `docs/source/annotated/GSToolbox\Animation\IOLib.Aii.md` | $FD | 1164 |
| 6.10 | `GSToolbox\Animation\InitSeg.aii` | `docs/source/annotated/GSToolbox\Animation\InitSeg.aii.md` | $FD | 519 |
| 6.11 | `GSToolbox\Animation\Makefile` | `docs/source/annotated/GSToolbox\Animation\Makefile.md` | $FD | 67 |
| 6.12 | `GSToolbox\Animation\ScrollStuff.aii` | `docs/source/annotated/GSToolbox\Animation\ScrollStuff.aii.md` | $FD | 628 |
| 6.13 | `GSToolbox\Animation\ToolHead.aii` | `docs/source/annotated/GSToolbox\Animation\ToolHead.aii.md` | $FD | 1795 |
| 6.14 | `GSToolbox\Animation\ToolYank.aii` | `docs/source/annotated/GSToolbox\Animation\ToolYank.aii.md` | $FD | 126 |
| 6.15 | `GSToolbox\Animation\all.game.macros` | `docs/source/annotated/GSToolbox\Animation\all.game.macros.md` | $FD | 4238 |
| 6.16 | `GSToolbox\Animation\anim.data.aii` | `docs/source/annotated/GSToolbox\Animation\anim.data.aii.md` | $FD | 79 |
| 6.17 | `GSToolbox\Animation\anim.equates` | `docs/source/annotated/GSToolbox\Animation\anim.equates.md` | $FD | 287 |
| 6.18 | `GSToolbox\Animation\anim.globals` | `docs/source/annotated/GSToolbox\Animation\anim.globals.md` | $FD | 399 |
| 6.19 | `GSToolbox\Animation\anim.macros` | `docs/source/annotated/GSToolbox\Animation\anim.macros.md` | $FD | 292 |
| 6.20 | `GSToolbox\AppleTalk\aptalk.aii` | `docs/source/annotated/GSToolbox\AppleTalk\aptalk.aii.md` | - | 1973 |
| 6.21 | `GSToolbox\AppleTalk\atp_includes.aii` | `docs/source/annotated/GSToolbox\AppleTalk\atp_includes.aii.md` | - | 3717 |
| 6.22 | `GSToolbox\AppleTalk\lap_includes.aii` | `docs/source/annotated/GSToolbox\AppleTalk\lap_includes.aii.md` | - | 2930 |
| 6.23 | `GSToolbox\Kidding\Kidding.asm` | `docs/source/annotated/GSToolbox\Kidding\Kidding.asm.md` | - | 384 |
| 6.24 | `GSToolbox\Kidding\MoreKidding.asm` | `docs/source/annotated/GSToolbox\Kidding\MoreKidding.asm.md` | - | 191 |
| 6.25 | `GSToolbox\MIDISynth\Buffer.aii` | `docs/source/annotated/GSToolbox\MIDISynth\Buffer.aii.md` | $FD | 766 |
| 6.26 | `GSToolbox\MIDISynth\MIDISynth.aii` | `docs/source/annotated/GSToolbox\MIDISynth\MIDISynth.aii.md` | $FD | 1164 |
| 6.27 | `GSToolbox\MIDISynth\Midi.Control.aii` | `docs/source/annotated/GSToolbox\MIDISynth\Midi.Control.aii.md` | $FD | 1009 |
| 6.28 | `GSToolbox\MIDISynth\Midi.Driver.aii` | `docs/source/annotated/GSToolbox\MIDISynth\Midi.Driver.aii.md` | $FD | 357 |
| 6.29 | `GSToolbox\MIDISynth\Note.Macros` | `docs/source/annotated/GSToolbox\MIDISynth\Note.Macros.md` | $FD | 195 |
| 6.30 | `GSToolbox\MIDISynth\NoteOff.aii` | `docs/source/annotated/GSToolbox\MIDISynth\NoteOff.aii.md` | $FD | 673 |
| 6.31 | `GSToolbox\MIDISynth\NoteOn.aii` | `docs/source/annotated/GSToolbox\MIDISynth\NoteOn.aii.md` | $FD | 1526 |
| 6.32 | `GSToolbox\MIDISynth\Tables.aii` | `docs/source/annotated/GSToolbox\MIDISynth\Tables.aii.md` | $FD | 307 |
| 6.33 | `GSToolbox\MIDISynth\ToolCalls.aii` | `docs/source/annotated/GSToolbox\MIDISynth\ToolCalls.aii.md` | $FD | 3792 |
| 6.34 | `GSToolbox\MIDISynth\Update.aii` | `docs/source/annotated/GSToolbox\MIDISynth\Update.aii.md` | $FD | 933 |
| 6.35 | `GSToolbox\MIDISynth\makefile` | `docs/source/annotated/GSToolbox\MIDISynth\makefile.md` | $FD | 94 |
| 6.36 | `GSToolbox\MIDISynth\ns.equ` | `docs/source/annotated/GSToolbox\MIDISynth\ns.equ.md` | $FD | 589 |
| 6.37 | `GSToolbox\MediaCtlTool\MediaCtrlMgr.asm` | `docs/source/annotated/GSToolbox\MediaCtlTool\MediaCtrlMgr.asm.md` | - | 4805 |
| 6.38 | `GSToolbox\MediaCtlTool\MediaCtrlMgr.equ` | `docs/source/annotated/GSToolbox\MediaCtlTool\MediaCtrlMgr.equ.md` | - | 108 |
| 6.39 | `GSToolbox\MediaCtlTool\Release Notes.MediaCtlTool` | `docs/source/annotated/GSToolbox\MediaCtlTool\Release Notes.MediaCtlTool.md` | - | 12 |
| 6.40 | `GSToolbox\MediaCtlTool\dialogdata.asm` | `docs/source/annotated/GSToolbox\MediaCtlTool\dialogdata.asm.md` | - | 181 |
| 6.41 | `GSToolbox\MediaCtlTool\makefile` | `docs/source/annotated/GSToolbox\MediaCtlTool\makefile.md` | - | 17 |
| 6.42 | `GSToolbox\MediaCtlTool\special.macros` | `docs/source/annotated/GSToolbox\MediaCtlTool\special.macros.md` | - | 101 |
| 6.43 | `GSToolbox\Midi\Drivers\Apple.Midi\apple.midi.aii` | `docs/source/annotated/GSToolbox\Midi\Drivers\Apple.Midi\apple.midi.aii.md` | $FD | 979 |
| 6.44 | `GSToolbox\Midi\Drivers\Apple.Midi\makefile` | `docs/source/annotated/GSToolbox\Midi\Drivers\Apple.Midi\makefile.md` | $FD | 36 |
| 6.45 | `GSToolbox\Midi\Drivers\Card6850.Midi\card6850.midi.aii` | `docs/source/annotated/GSToolbox\Midi\Drivers\Card6850.Midi\card6850.midi.aii.md` | $FD | 1156 |
| 6.46 | `GSToolbox\Midi\Drivers\Card6850.Midi\makefile` | `docs/source/annotated/GSToolbox\Midi\Drivers\Card6850.Midi\makefile.md` | $FD | 34 |
| 6.47 | `GSToolbox\Midi\MidiTools\E16.MIDI` | `docs/source/annotated/GSToolbox\Midi\MidiTools\E16.MIDI.md` | $FD | 103 |
| 6.48 | `GSToolbox\Midi\MidiTools\M16.MIDI` | `docs/source/annotated/GSToolbox\Midi\MidiTools\M16.MIDI.md` | $FD | 108 |
| 6.49 | `GSToolbox\Midi\MidiTools\makefile` | `docs/source/annotated/GSToolbox\Midi\MidiTools\makefile.md` | $FD | 124 |
| 6.50 | `GSToolbox\Midi\MidiTools\midi.buffer.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.buffer.aii.md` | $FD | 993 |
| 6.51 | `GSToolbox\Midi\MidiTools\midi.clock.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.clock.aii.md` | $FD | 708 |
| 6.52 | `GSToolbox\Midi\MidiTools\midi.control.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.control.aii.md` | $FD | 962 |
| 6.53 | `GSToolbox\Midi\MidiTools\midi.convert.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.convert.aii.md` | $FD | 34 |
| 6.54 | `GSToolbox\Midi\MidiTools\midi.device.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.device.aii.md` | $FD | 505 |
| 6.55 | `GSToolbox\Midi\MidiTools\midi.equ.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.equ.aii.md` | $FD | 398 |
| 6.56 | `GSToolbox\Midi\MidiTools\midi.glue.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.glue.aii.md` | $FD | 242 |
| 6.57 | `GSToolbox\Midi\MidiTools\midi.info.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.info.aii.md` | $FD | 249 |
| 6.58 | `GSToolbox\Midi\MidiTools\midi.macros` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.macros.md` | $FD | 61 |
| 6.59 | `GSToolbox\Midi\MidiTools\midi.main.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.main.aii.md` | $FD | 741 |
| 6.60 | `GSToolbox\Midi\MidiTools\midi.notes.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.notes.aii.md` | $FD | 515 |
| 6.61 | `GSToolbox\Midi\MidiTools\midi.play.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.play.aii.md` | $FD | 47 |
| 6.62 | `GSToolbox\Midi\MidiTools\midi.read.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.read.aii.md` | $FD | 347 |
| 6.63 | `GSToolbox\Midi\MidiTools\midi.record.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.record.aii.md` | $FD | 47 |
| 6.64 | `GSToolbox\Midi\MidiTools\midi.write.aii` | `docs/source/annotated/GSToolbox\Midi\MidiTools\midi.write.aii.md` | $FD | 433 |
| 6.65 | `GSToolbox\Patch\Patch2\BigQDStartup.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\BigQDStartup.asm.md` | - | 226 |
| 6.66 | `GSToolbox\Patch\Patch2\Desk.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\Desk.asm.md` | - | 440 |
| 6.67 | `GSToolbox\Patch\Patch2\TS2` | `docs/source/annotated/GSToolbox\Patch\Patch2\TS2.md` | - | 443 |
| 6.68 | `GSToolbox\Patch\Patch2\adb.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\adb.asm.md` | - | 520 |
| 6.69 | `GSToolbox\Patch\Patch2\cursor.patch.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\cursor.patch.asm.md` | - | 285 |
| 6.70 | `GSToolbox\Patch\Patch2\event.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\event.asm.md` | - | 655 |
| 6.71 | `GSToolbox\Patch\Patch2\im.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\im.asm.md` | - | 218 |
| 6.72 | `GSToolbox\Patch\Patch2\initseg.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\initseg.asm.md` | - | 290 |
| 6.73 | `GSToolbox\Patch\Patch2\install.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\install.asm.md` | - | 312 |
| 6.74 | `GSToolbox\Patch\Patch2\makefile` | `docs/source/annotated/GSToolbox\Patch\Patch2\makefile.md` | - | 341 |
| 6.75 | `GSToolbox\Patch\Patch2\misc.tools.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\misc.tools.asm.md` | - | 1670 |
| 6.76 | `GSToolbox\Patch\Patch2\mm.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\mm.asm.md` | - | 910 |
| 6.77 | `GSToolbox\Patch\Patch2\qd.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\qd.asm.md` | - | 2013 |
| 6.78 | `GSToolbox\Patch\Patch2\rdf.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\rdf.asm.md` | - | 1435 |
| 6.79 | `GSToolbox\Patch\Patch2\sane.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\sane.asm.md` | - | 268 |
| 6.80 | `GSToolbox\Patch\Patch2\scheduler.pch` | `docs/source/annotated/GSToolbox\Patch\Patch2\scheduler.pch.md` | - | 57 |
| 6.81 | `GSToolbox\Patch\Patch2\slab.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\slab.asm.md` | - | 107 |
| 6.82 | `GSToolbox\Patch\Patch2\sound.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\sound.asm.md` | - | 252 |
| 6.83 | `GSToolbox\Patch\Patch2\special.macros` | `docs/source/annotated/GSToolbox\Patch\Patch2\special.macros.md` | - | 18 |
| 6.84 | `GSToolbox\Patch\Patch2\strip.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\strip.asm.md` | - | 142 |
| 6.85 | `GSToolbox\Patch\Patch2\text.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\text.asm.md` | - | 2 |
| 6.86 | `GSToolbox\Patch\Patch2\text.tools.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\text.tools.asm.md` | - | 298 |
| 6.87 | `GSToolbox\Patch\Patch2\tl.asm` | `docs/source/annotated/GSToolbox\Patch\Patch2\tl.asm.md` | - | 182 |
| 6.88 | `GSToolbox\Patch\Patch3\ControlMgr.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\ControlMgr.pch.md` | - | 1208 |
| 6.89 | `GSToolbox\Patch\Patch3\Cursor.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\Cursor.pch.md` | - | 487 |
| 6.90 | `GSToolbox\Patch\Patch3\Desk.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\Desk.pch.md` | - | 1022 |
| 6.91 | `GSToolbox\Patch\Patch3\DialogMgr.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\DialogMgr.pch.md` | - | 802 |
| 6.92 | `GSToolbox\Patch\Patch3\EventMgr.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\EventMgr.pch.md` | - | 294 |
| 6.93 | `GSToolbox\Patch\Patch3\FontMgr.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\FontMgr.pch.md` | - | 1334 |
| 6.94 | `GSToolbox\Patch\Patch3\InitCode.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\InitCode.pch.md` | - | 266 |
| 6.95 | `GSToolbox\Patch\Patch3\IntMath.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\IntMath.pch.md` | - | 251 |
| 6.96 | `GSToolbox\Patch\Patch3\LineEdit.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\LineEdit.pch.md` | - | 344 |
| 6.97 | `GSToolbox\Patch\Patch3\ListMgr.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\ListMgr.pch.md` | - | 359 |
| 6.98 | `GSToolbox\Patch\Patch3\Locator.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\Locator.pch.md` | - | 2047 |
| 6.99 | `GSToolbox\Patch\Patch3\Memory.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\Memory.pch.md` | - | 500 |
| 6.100 | `GSToolbox\Patch\Patch3\MenuMgr.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\MenuMgr.pch.md` | - | 3509 |
| 6.101 | `GSToolbox\Patch\Patch3\Misc.tools.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\Misc.tools.pch.md` | - | 3201 |
| 6.102 | `GSToolbox\Patch\Patch3\QD.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\QD.pch.md` | - | 2182 |
| 6.103 | `GSToolbox\Patch\Patch3\QGRegions.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\QGRegions.pch.md` | - | 273 |
| 6.104 | `GSToolbox\Patch\Patch3\QuickerGraph.make` | `docs/source/annotated/GSToolbox\Patch\Patch3\QuickerGraph.make.md` | - | 36 |
| 6.105 | `GSToolbox\Patch\Patch3\QuickerGraph.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\QuickerGraph.pch.md` | - | 238 |
| 6.106 | `GSToolbox\Patch\Patch3\Scrap.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\Scrap.pch.md` | - | 492 |
| 6.107 | `GSToolbox\Patch\Patch3\Slabs.Pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\Slabs.Pch.md` | - | 140 |
| 6.108 | `GSToolbox\Patch\Patch3\Slice.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\Slice.pch.md` | - | 2128 |
| 6.109 | `GSToolbox\Patch\Patch3\Sound.aii` | `docs/source/annotated/GSToolbox\Patch\Patch3\Sound.aii.md` | - | 193 |
| 6.110 | `GSToolbox\Patch\Patch3\TS3` | `docs/source/annotated/GSToolbox\Patch\Patch3\TS3.md` | - | 520 |
| 6.111 | `GSToolbox\Patch\Patch3\Text.Tools.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\Text.Tools.pch.md` | - | 186 |
| 6.112 | `GSToolbox\Patch\Patch3\TextDraw.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\TextDraw.pch.md` | - | 544 |
| 6.113 | `GSToolbox\Patch\Patch3\WindMgr.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\WindMgr.pch.md` | - | 2083 |
| 6.114 | `GSToolbox\Patch\Patch3\install.asm` | `docs/source/annotated/GSToolbox\Patch\Patch3\install.asm.md` | - | 294 |
| 6.115 | `GSToolbox\Patch\Patch3\makefile` | `docs/source/annotated/GSToolbox\Patch\Patch3\makefile.md` | - | 199 |
| 6.116 | `GSToolbox\Patch\Patch3\sane.pch` | `docs/source/annotated/GSToolbox\Patch\Patch3\sane.pch.md` | - | 129 |
| 6.117 | `GSToolbox\Patch\Patch3\ts3.makeout` | `docs/source/annotated/GSToolbox\Patch\Patch3\ts3.makeout.md` | - | 93 |
| 6.118 | `GSToolbox\Patch\Setup\makefile` | `docs/source/annotated/GSToolbox\Patch\Setup\makefile.md` | - | 63 |
| 6.119 | `GSToolbox\Patch\Setup\setup.asm` | `docs/source/annotated/GSToolbox\Patch\Setup\setup.asm.md` | - | 610 |
| 6.120 | `GSToolbox\Patch\build` | `docs/source/annotated/GSToolbox\Patch\build.md` | - | 23 |
| 6.121 | `GSToolbox\PrinterDrivers\AppleTalk\appletalk.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\AppleTalk\appletalk.asm.md` | - | 1638 |
| 6.122 | `GSToolbox\PrinterDrivers\AppleTalk\dialogdata.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\AppleTalk\dialogdata.asm.md` | - | 125 |
| 6.123 | `GSToolbox\PrinterDrivers\AppleTalk\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\AppleTalk\makefile.md` | - | 10 |
| 6.124 | `GSToolbox\PrinterDrivers\AppleTalk\special.macros` | `docs/source/annotated/GSToolbox\PrinterDrivers\AppleTalk\special.macros.md` | - | 41 |
| 6.125 | `GSToolbox\PrinterDrivers\DummyFile` | `docs/source/annotated/GSToolbox\PrinterDrivers\DummyFile.md` | - | 1 |
| 6.126 | `GSToolbox\PrinterDrivers\Epson\dialogdata.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\Epson\dialogdata.asm.md` | - | 1073 |
| 6.127 | `GSToolbox\PrinterDrivers\Epson\epson.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\Epson\epson.asm.md` | - | 13166 |
| 6.128 | `GSToolbox\PrinterDrivers\Epson\epson.macros` | `docs/source/annotated/GSToolbox\PrinterDrivers\Epson\epson.macros.md` | - | 92 |
| 6.129 | `GSToolbox\PrinterDrivers\Epson\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\Epson\makefile.md` | - | 12 |
| 6.130 | `GSToolbox\PrinterDrivers\GraphiCard\dialogdata.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\GraphiCard\dialogdata.asm.md` | - | 141 |
| 6.131 | `GSToolbox\PrinterDrivers\GraphiCard\graphicard.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\GraphiCard\graphicard.asm.md` | - | 1046 |
| 6.132 | `GSToolbox\PrinterDrivers\GraphiCard\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\GraphiCard\makefile.md` | - | 10 |
| 6.133 | `GSToolbox\PrinterDrivers\GraphiCard\special.macros` | `docs/source/annotated/GSToolbox\PrinterDrivers\GraphiCard\special.macros.md` | - | 10 |
| 6.134 | `GSToolbox\PrinterDrivers\HP.DESKJET\README` | `docs/source/annotated/GSToolbox\PrinterDrivers\HP.DESKJET\README.md` | - | 59 |
| 6.135 | `GSToolbox\PrinterDrivers\HP.DESKJET\RELEASE.NOTES` | `docs/source/annotated/GSToolbox\PrinterDrivers\HP.DESKJET\RELEASE.NOTES.md` | - | 197 |
| 6.136 | `GSToolbox\PrinterDrivers\HP.DESKJET\dialog.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\HP.DESKJET\dialog.aii.md` | - | 938 |
| 6.137 | `GSToolbox\PrinterDrivers\HP.DESKJET\dialogdata.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\HP.DESKJET\dialogdata.aii.md` | - | 624 |
| 6.138 | `GSToolbox\PrinterDrivers\HP.DESKJET\entry.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\HP.DESKJET\entry.aii.md` | - | 499 |
| 6.139 | `GSToolbox\PrinterDrivers\HP.DESKJET\equates.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\HP.DESKJET\equates.aii.md` | - | 199 |
| 6.140 | `GSToolbox\PrinterDrivers\HP.DESKJET\imager.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\HP.DESKJET\imager.aii.md` | - | 1141 |
| 6.141 | `GSToolbox\PrinterDrivers\HP.DESKJET\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\HP.DESKJET\makefile.md` | - | 89 |
| 6.142 | `GSToolbox\PrinterDrivers\HP.DESKJET\metrics.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\HP.DESKJET\metrics.aii.md` | - | 859 |
| 6.143 | `GSToolbox\PrinterDrivers\HP.DESKJET\printloop.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\HP.DESKJET\printloop.aii.md` | - | 1097 |
| 6.144 | `GSToolbox\PrinterDrivers\IWEm\BuildIWEm` | `docs/source/annotated/GSToolbox\PrinterDrivers\IWEm\BuildIWEm.md` | - | 291 |
| 6.145 | `GSToolbox\PrinterDrivers\IWEm\IWEm` | `docs/source/annotated/GSToolbox\PrinterDrivers\IWEm\IWEm.md` | - | 289 |
| 6.146 | `GSToolbox\PrinterDrivers\IWEm\IWEm Release Notes` | `docs/source/annotated/GSToolbox\PrinterDrivers\IWEm\IWEm Release Notes.md` | - | 21 |
| 6.147 | `GSToolbox\PrinterDrivers\IWEm\IWEm.Src` | `docs/source/annotated/GSToolbox\PrinterDrivers\IWEm\IWEm.Src.md` | - | 2117 |
| 6.148 | `GSToolbox\PrinterDrivers\IWEm\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\IWEm\makefile.md` | - | 4 |
| 6.149 | `GSToolbox\PrinterDrivers\IW\IW.ASM` | `docs/source/annotated/GSToolbox\PrinterDrivers\IW\IW.ASM.md` | - | 521 |
| 6.150 | `GSToolbox\PrinterDrivers\IW\dialogdata.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\IW\dialogdata.asm.md` | - | 927 |
| 6.151 | `GSToolbox\PrinterDrivers\IW\hld.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\IW\hld.asm.md` | - | 7023 |
| 6.152 | `GSToolbox\PrinterDrivers\IW\iw.macros` | `docs/source/annotated/GSToolbox\PrinterDrivers\IW\iw.macros.md` | - | 82 |
| 6.153 | `GSToolbox\PrinterDrivers\IW\lld.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\IW\lld.asm.md` | - | 6676 |
| 6.154 | `GSToolbox\PrinterDrivers\IW\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\IW\makefile.md` | - | 36 |
| 6.155 | `GSToolbox\PrinterDrivers\LQ\README` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\README.md` | - | 293 |
| 6.156 | `GSToolbox\PrinterDrivers\LQ\RELEASE.NOTES` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\RELEASE.NOTES.md` | - | 1176 |
| 6.157 | `GSToolbox\PrinterDrivers\LQ\dialog.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\dialog.aii.md` | - | 1302 |
| 6.158 | `GSToolbox\PrinterDrivers\LQ\dialogdata.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\dialogdata.aii.md` | - | 949 |
| 6.159 | `GSToolbox\PrinterDrivers\LQ\entry.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\entry.aii.md` | - | 540 |
| 6.160 | `GSToolbox\PrinterDrivers\LQ\equates.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\equates.aii.md` | - | 337 |
| 6.161 | `GSToolbox\PrinterDrivers\LQ\imager.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\imager.aii.md` | - | 3654 |
| 6.162 | `GSToolbox\PrinterDrivers\LQ\imagerdata.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\imagerdata.aii.md` | - | 192 |
| 6.163 | `GSToolbox\PrinterDrivers\LQ\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\makefile.md` | - | 98 |
| 6.164 | `GSToolbox\PrinterDrivers\LQ\metrics.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\metrics.aii.md` | - | 1414 |
| 6.165 | `GSToolbox\PrinterDrivers\LQ\printloop.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\printloop.aii.md` | - | 2189 |
| 6.166 | `GSToolbox\PrinterDrivers\LQ\spool.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\LQ\spool.aii.md` | - | 873 |
| 6.167 | `GSToolbox\PrinterDrivers\LW\dialogdata.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\LW\dialogdata.asm.md` | - | 639 |
| 6.168 | `GSToolbox\PrinterDrivers\LW\gs.dict` | `docs/source/annotated/GSToolbox\PrinterDrivers\LW\gs.dict.md` | - | 2047 |
| 6.169 | `GSToolbox\PrinterDrivers\LW\laserwriter` | `docs/source/annotated/GSToolbox\PrinterDrivers\LW\laserwriter.md` | - | 630 |
| 6.170 | `GSToolbox\PrinterDrivers\LW\lw.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\LW\lw.asm.md` | - | 11798 |
| 6.171 | `GSToolbox\PrinterDrivers\LW\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\LW\makefile.md` | - | 21 |
| 6.172 | `GSToolbox\PrinterDrivers\LW\prepfile.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\LW\prepfile.asm.md` | - | 593 |
| 6.173 | `GSToolbox\PrinterDrivers\LW\special.macros` | `docs/source/annotated/GSToolbox\PrinterDrivers\LW\special.macros.md` | - | 55 |
| 6.174 | `GSToolbox\PrinterDrivers\Modem\dialogdata.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\Modem\dialogdata.asm.md` | - | 124 |
| 6.175 | `GSToolbox\PrinterDrivers\Modem\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\Modem\makefile.md` | - | 9 |
| 6.176 | `GSToolbox\PrinterDrivers\Modem\modem.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\Modem\modem.asm.md` | - | 1360 |
| 6.177 | `GSToolbox\PrinterDrivers\Modem\special.macros` | `docs/source/annotated/GSToolbox\PrinterDrivers\Modem\special.macros.md` | - | 10 |
| 6.178 | `GSToolbox\PrinterDrivers\NEW.IW\README` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\README.md` | - | 305 |
| 6.179 | `GSToolbox\PrinterDrivers\NEW.IW\RELEASE.NOTES` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\RELEASE.NOTES.md` | - | 955 |
| 6.180 | `GSToolbox\PrinterDrivers\NEW.IW\dialog.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\dialog.aii.md` | - | 1219 |
| 6.181 | `GSToolbox\PrinterDrivers\NEW.IW\dialogdata.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\dialogdata.aii.md` | - | 845 |
| 6.182 | `GSToolbox\PrinterDrivers\NEW.IW\entry.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\entry.aii.md` | - | 558 |
| 6.183 | `GSToolbox\PrinterDrivers\NEW.IW\equates.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\equates.aii.md` | - | 285 |
| 6.184 | `GSToolbox\PrinterDrivers\NEW.IW\imager.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\imager.aii.md` | - | 3526 |
| 6.185 | `GSToolbox\PrinterDrivers\NEW.IW\imagerdata.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\imagerdata.aii.md` | - | 324 |
| 6.186 | `GSToolbox\PrinterDrivers\NEW.IW\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\makefile.md` | - | 97 |
| 6.187 | `GSToolbox\PrinterDrivers\NEW.IW\metrics.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\metrics.aii.md` | - | 1223 |
| 6.188 | `GSToolbox\PrinterDrivers\NEW.IW\printloop.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\printloop.aii.md` | - | 2228 |
| 6.189 | `GSToolbox\PrinterDrivers\NEW.IW\spool.aii` | `docs/source/annotated/GSToolbox\PrinterDrivers\NEW.IW\spool.aii.md` | - | 902 |
| 6.190 | `GSToolbox\PrinterDrivers\Printer\dialogdata.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\Printer\dialogdata.asm.md` | - | 126 |
| 6.191 | `GSToolbox\PrinterDrivers\Printer\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\Printer\makefile.md` | - | 9 |
| 6.192 | `GSToolbox\PrinterDrivers\Printer\printer.asm` | `docs/source/annotated/GSToolbox\PrinterDrivers\Printer\printer.asm.md` | - | 1372 |
| 6.193 | `GSToolbox\PrinterDrivers\Printer\special.macros` | `docs/source/annotated/GSToolbox\PrinterDrivers\Printer\special.macros.md` | - | 10 |
| 6.194 | `GSToolbox\PrinterDrivers\TABASCO\communications.a` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\communications.a.md` | - | 643 |
| 6.195 | `GSToolbox\PrinterDrivers\TABASCO\dialog.a` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\dialog.a.md` | - | 1336 |
| 6.196 | `GSToolbox\PrinterDrivers\TABASCO\dialogdata.a` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\dialogdata.a.md` | - | 699 |
| 6.197 | `GSToolbox\PrinterDrivers\TABASCO\entry.a` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\entry.a.md` | - | 489 |
| 6.198 | `GSToolbox\PrinterDrivers\TABASCO\equates.h` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\equates.h.md` | - | 234 |
| 6.199 | `GSToolbox\PrinterDrivers\TABASCO\imager.a` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\imager.a.md` | - | 1355 |
| 6.200 | `GSToolbox\PrinterDrivers\TABASCO\makefile` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\makefile.md` | - | 112 |
| 6.201 | `GSToolbox\PrinterDrivers\TABASCO\metrics.a` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\metrics.a.md` | - | 871 |
| 6.202 | `GSToolbox\PrinterDrivers\TABASCO\patchprocs.a` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\patchprocs.a.md` | - | 1963 |
| 6.203 | `GSToolbox\PrinterDrivers\TABASCO\printloop.a` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\printloop.a.md` | - | 1273 |
| 6.204 | `GSToolbox\PrinterDrivers\TABASCO\readme` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\readme.md` | - | 158 |
| 6.205 | `GSToolbox\PrinterDrivers\TABASCO\release_notes` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\release_notes.md` | - | 762 |
| 6.206 | `GSToolbox\PrinterDrivers\TABASCO\spool.a` | `docs/source/annotated/GSToolbox\PrinterDrivers\TABASCO\spool.a.md` | - | 918 |
| 6.207 | `GSToolbox\ROM\GetFFFromExp` | `docs/source/annotated/GSToolbox\ROM\GetFFFromExp.md` | - | 7 |
| 6.208 | `GSToolbox\ROM\GetFFFromGood` | `docs/source/annotated/GSToolbox\ROM\GetFFFromGood.md` | - | 7 |
| 6.209 | `GSToolbox\ROM\MakeFile` | `docs/source/annotated/GSToolbox\ROM\MakeFile.md` | - | 521 |
| 6.210 | `GSToolbox\ROM\UpdateTools` | `docs/source/annotated/GSToolbox\ROM\UpdateTools.md` | - | 27 |
| 6.211 | `GSToolbox\ResourceMgr\ResDebugCode.a` | `docs/source/annotated/GSToolbox\ResourceMgr\ResDebugCode.a.md` | - | 611 |
| 6.212 | `GSToolbox\ResourceMgr\Resource.a` | `docs/source/annotated/GSToolbox\ResourceMgr\Resource.a.md` | - | 10775 |
| 6.213 | `GSToolbox\ResourceMgr\dummy` | `docs/source/annotated/GSToolbox\ResourceMgr\dummy.md` | - | 1 |
| 6.214 | `GSToolbox\ResourceMgr\makefile` | `docs/source/annotated/GSToolbox\ResourceMgr\makefile.md` | - | 13 |
| 6.215 | `GSToolbox\ResourceMgr\resource.macros` | `docs/source/annotated/GSToolbox\ResourceMgr\resource.macros.md` | - | 243 |
| 6.216 | `GSToolbox\Sys.Resources\Dialog.aii` | `docs/source/annotated/GSToolbox\Sys.Resources\Dialog.aii.md` | - | 670 |
| 6.217 | `GSToolbox\Sys.Resources\FrameControl.aii` | `docs/source/annotated/GSToolbox\Sys.Resources\FrameControl.aii.md` | - | 443 |
| 6.218 | `GSToolbox\Sys.Resources\IconButton.aii` | `docs/source/annotated/GSToolbox\Sys.Resources\IconButton.aii.md` | - | 2020 |
| 6.219 | `GSToolbox\Sys.Resources\Launcher.aii` | `docs/source/annotated/GSToolbox\Sys.Resources\Launcher.aii.md` | - | 1364 |
| 6.220 | `GSToolbox\Sys.Resources\Launcher.mac` | `docs/source/annotated/GSToolbox\Sys.Resources\Launcher.mac.md` | - | 348 |
| 6.221 | `GSToolbox\Sys.Resources\New.Stack.Macros` | `docs/source/annotated/GSToolbox\Sys.Resources\New.Stack.Macros.md` | - | 436 |
| 6.222 | `GSToolbox\Sys.Resources\makefile` | `docs/source/annotated/GSToolbox\Sys.Resources\makefile.md` | - | 41 |
| 6.223 | `GSToolbox\Sys.Resources\sys.resources.r` | `docs/source/annotated/GSToolbox\Sys.Resources\sys.resources.r.md` | - | 1624 |
| 6.224 | `GSToolbox\Sys.Resources\thermodial.aii` | `docs/source/annotated/GSToolbox\Sys.Resources\thermodial.aii.md` | - | 861 |
| 6.225 | `GSToolbox\ToolPatch\ToolPatch.asm` | `docs/source/annotated/GSToolbox\ToolPatch\ToolPatch.asm.md` | - | 84 |
| 6.226 | `GSToolbox\ToolPatch\ToolPatchEquates.asm` | `docs/source/annotated/GSToolbox\ToolPatch\ToolPatchEquates.asm.md` | - | 3 |
| 6.227 | `GSToolbox\VideoMix\Equates.asm` | `docs/source/annotated/GSToolbox\VideoMix\Equates.asm.md` | - | 196 |
| 6.228 | `GSToolbox\VideoMix\VD.asm` | `docs/source/annotated/GSToolbox\VideoMix\VD.asm.md` | - | 3570 |
| 6.229 | `GSToolbox\VideoMix\makefile` | `docs/source/annotated/GSToolbox\VideoMix\makefile.md` | - | 11 |
| 6.230 | `GSToolbox\build.rom` | `docs/source/annotated/GSToolbox\build.rom.md` | - | 31 |
| 6.231 | `GSToolbox\build.tools` | `docs/source/annotated/GSToolbox\build.tools.md` | - | 117 |
| 6.232 | `GSToolbox\sys.equs.asm` | `docs/source/annotated/GSToolbox\sys.equs.asm.md` | - | 1444 |
| 6.233 | `GSToolbox\sys.equs.asm.lst` | `docs/source/annotated/GSToolbox\sys.equs.asm.lst.md` | - | 14 |
| 6.234 | `GSToolbox\tl\MessageCenter.asm` | `docs/source/annotated/GSToolbox\tl\MessageCenter.asm.md` | $FE | 499 |
| 6.235 | `GSToolbox\tl\loading.asm` | `docs/source/annotated/GSToolbox\tl\loading.asm.md` | $FE | 1557 |
| 6.236 | `GSToolbox\tl\makefile` | `docs/source/annotated/GSToolbox\tl\makefile.md` | $FE | 43 |
| 6.237 | `GSToolbox\tl\mount.asm` | `docs/source/annotated/GSToolbox\tl\mount.asm.md` | $FE | 1524 |
| 6.238 | `GSToolbox\tl\msgbyname.asm` | `docs/source/annotated/GSToolbox\tl\msgbyname.asm.md` | $FE | 535 |
| 6.239 | `GSToolbox\tl\startstop.asm` | `docs/source/annotated/GSToolbox\tl\startstop.asm.md` | $FE | 2389 |
| 6.240 | `GSToolbox\tl\textstate.asm` | `docs/source/annotated/GSToolbox\tl\textstate.asm.md` | $FE | 835 |
| 6.241 | `GSToolbox\tl\tl.asm` | `docs/source/annotated/GSToolbox\tl\tl.asm.md` | $FE | 2746 |
| 6.242 | `GSToolbox\tl\tl.equates.asm` | `docs/source/annotated/GSToolbox\tl\tl.equates.asm.md` | $FE | 99 |
| 6.243 | `GSToolbox\tl\tl.loader.asm` | `docs/source/annotated/GSToolbox\tl\tl.loader.asm.md` | $FE | 118 |
## Phase 7: GS.OS Core

**Files:** 63 | **Lines:** 137,970

| # | Original Source | Annotation Location | Bank | Lines |
|---|-----------------|---------------------|------|-------|
| 7.01 | `GS.OS\FSTs\AppleShare\MakeFile` | `docs/source/annotated/GS.OS\FSTs\AppleShare\MakeFile.md` | - | 94 |
| 7.02 | `GS.OS\FSTs\AppleShare\Src\ChangePath.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\ChangePath.aii.md` | - | 317 |
| 7.03 | `GS.OS\FSTs\AppleShare\Src\ClearBackup.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\ClearBackup.aii.md` | - | 62 |
| 7.04 | `GS.OS\FSTs\AppleShare\Src\Close.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Close.aii.md` | - | 170 |
| 7.05 | `GS.OS\FSTs\AppleShare\Src\Create.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Create.aii.md` | - | 454 |
| 7.06 | `GS.OS\FSTs\AppleShare\Src\Data.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Data.aii.md` | - | 83 |
| 7.07 | `GS.OS\FSTs\AppleShare\Src\Destroy.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Destroy.aii.md` | - | 66 |
| 7.08 | `GS.OS\FSTs\AppleShare\Src\EOF.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\EOF.aii.md` | - | 392 |
| 7.09 | `GS.OS\FSTs\AppleShare\Src\Equates.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Equates.aii.md` | - | 901 |
| 7.10 | `GS.OS\FSTs\AppleShare\Src\FindPath.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\FindPath.aii.md` | - | 957 |
| 7.11 | `GS.OS\FSTs\AppleShare\Src\Flush.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Flush.aii.md` | - | 210 |
| 7.12 | `GS.OS\FSTs\AppleShare\Src\GetDevnum.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\GetDevnum.aii.md` | - | 95 |
| 7.13 | `GS.OS\FSTs\AppleShare\Src\GetDir.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\GetDir.aii.md` | - | 1042 |
| 7.14 | `GS.OS\FSTs\AppleShare\Src\GetInfo.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\GetInfo.aii.md` | - | 843 |
| 7.15 | `GS.OS\FSTs\AppleShare\Src\Header.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Header.aii.md` | - | 590 |
| 7.16 | `GS.OS\FSTs\AppleShare\Src\JudgeName.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\JudgeName.aii.md` | - | 288 |
| 7.17 | `GS.OS\FSTs\AppleShare\Src\Mark.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Mark.aii.md` | - | 145 |
| 7.18 | `GS.OS\FSTs\AppleShare\Src\Open.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Open.aii.md` | - | 496 |
| 7.19 | `GS.OS\FSTs\AppleShare\Src\SendPacket.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\SendPacket.aii.md` | - | 993 |
| 7.20 | `GS.OS\FSTs\AppleShare\Src\SetInfo.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\SetInfo.aii.md` | - | 689 |
| 7.21 | `GS.OS\FSTs\AppleShare\Src\Specific.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Specific.aii.md` | - | 1989 |
| 7.22 | `GS.OS\FSTs\AppleShare\Src\Subs.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Subs.aii.md` | - | 1407 |
| 7.23 | `GS.OS\FSTs\AppleShare\Src\Time.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Time.aii.md` | - | 920 |
| 7.24 | `GS.OS\FSTs\AppleShare\Src\VolMod.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\VolMod.aii.md` | - | 983 |
| 7.25 | `GS.OS\FSTs\AppleShare\Src\Volume.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Volume.aii.md` | - | 246 |
| 7.26 | `GS.OS\FSTs\AppleShare\Src\Write.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\Write.aii.md` | - | 485 |
| 7.27 | `GS.OS\FSTs\AppleShare\Src\read.aii` | `docs/source/annotated/GS.OS\FSTs\AppleShare\Src\read.aii.md` | - | 800 |
| 7.28 | `GS.OS\FSTs\Character\Character.FST` | `docs/source/annotated/GS.OS\FSTs\Character\Character.FST.md` | - | 1712 |
| 7.29 | `GS.OS\FSTs\DOS3.3\DOS.FST.Identifiers` | `docs/source/annotated/GS.OS\FSTs\DOS3.3\DOS.FST.Identifiers.md` | - | 146 |
| 7.30 | `GS.OS\FSTs\DOS3.3\DOS.FST.storage` | `docs/source/annotated/GS.OS\FSTs\DOS3.3\DOS.FST.storage.md` | - | 100 |
| 7.31 | `GS.OS\FSTs\DOS3.3\DOS3.3.FST` | `docs/source/annotated/GS.OS\FSTs\DOS3.3\DOS3.3.FST.md` | - | 6544 |
| 7.32 | `GS.OS\FSTs\DOS3.3\my.all.macros` | `docs/source/annotated/GS.OS\FSTs\DOS3.3\my.all.macros.md` | - | 732 |
| 7.33 | `GS.OS\FSTs\DOS3.3\my.common.equ` | `docs/source/annotated/GS.OS\FSTs\DOS3.3\my.common.equ.md` | - | 390 |
| 7.34 | `GS.OS\FSTs\DOS3.3\param.records` | `docs/source/annotated/GS.OS\FSTs\DOS3.3\param.records.md` | - | 273 |
| 7.35 | `GS.OS\FSTs\HFS\hfs.fst.btree` | `docs/source/annotated/GS.OS\FSTs\HFS\hfs.fst.btree.md` | - | 14827 |
| 7.36 | `GS.OS\FSTs\HFS\hfs.fst.equ` | `docs/source/annotated/GS.OS\FSTs\HFS\hfs.fst.equ.md` | - | 800 |
| 7.37 | `GS.OS\FSTs\HFS\hfs.fst.main` | `docs/source/annotated/GS.OS\FSTs\HFS\hfs.fst.main.md` | - | 17492 |
| 7.38 | `GS.OS\FSTs\HighSierra\HS.FST.src` | `docs/source/annotated/GS.OS\FSTs\HighSierra\HS.FST.src.md` | - | 11413 |
| 7.39 | `GS.OS\FSTs\MSDos\MSDos.Calls.aii` | `docs/source/annotated/GS.OS\FSTs\MSDos\MSDos.Calls.aii.md` | - | 12115 |
| 7.40 | `GS.OS\FSTs\MSDos\MSDos.Data.aii` | `docs/source/annotated/GS.OS\FSTs\MSDos\MSDos.Data.aii.md` | - | 662 |
| 7.41 | `GS.OS\FSTs\MSDos\MSDos.Data.inc` | `docs/source/annotated/GS.OS\FSTs\MSDos\MSDos.Data.inc.md` | - | 155 |
| 7.42 | `GS.OS\FSTs\MSDos\MSDos.Subs.aii` | `docs/source/annotated/GS.OS\FSTs\MSDos\MSDos.Subs.aii.md` | - | 6779 |
| 7.43 | `GS.OS\FSTs\MSDos\MSDos.Subs.inc` | `docs/source/annotated/GS.OS\FSTs\MSDos\MSDos.Subs.inc.md` | - | 64 |
| 7.44 | `GS.OS\FSTs\MSDos\MSDos.aii` | `docs/source/annotated/GS.OS\FSTs\MSDos\MSDos.aii.md` | - | 441 |
| 7.45 | `GS.OS\FSTs\MSDos\MSDos.equ` | `docs/source/annotated/GS.OS\FSTs\MSDos\MSDos.equ.md` | - | 515 |
| 7.46 | `GS.OS\FSTs\Pascal\pascal.fst.aii` | `docs/source/annotated/GS.OS\FSTs\Pascal\pascal.fst.aii.md` | - | 7998 |
| 7.47 | `GS.OS\FSTs\ProDOS\Debugger` | `docs/source/annotated/GS.OS\FSTs\ProDOS\Debugger.md` | - | 3172 |
| 7.48 | `GS.OS\FSTs\ProDOS\ProDOS.FST` | `docs/source/annotated/GS.OS\FSTs\ProDOS\ProDOS.FST.md` | - | 21106 |
| 7.49 | `GS.OS\FSTs\ProDOS\pro.fst.revisions` | `docs/source/annotated/GS.OS\FSTs\ProDOS\pro.fst.revisions.md` | - | 1471 |
| 7.50 | `GS.OS\P8\Ancient History` | `docs/source/annotated/GS.OS\P8\Ancient History.md` | - | 880 |
| 7.51 | `GS.OS\P8\Loader.Expansion.Notes` | `docs/source/annotated/GS.OS\P8\Loader.Expansion.Notes.md` | - | 70 |
| 7.52 | `GS.OS\P8\MliSrc.aii` | `docs/source/annotated/GS.OS\P8\MliSrc.aii.md` | - | 8126 |
| 7.53 | `GS.OS\P8\P8.Drivers\CClock.n` | `docs/source/annotated/GS.OS\P8\P8.Drivers\CClock.n.md` | - | 183 |
| 7.54 | `GS.OS\P8\P8.Drivers\E16.8Bit` | `docs/source/annotated/GS.OS\P8\P8.Drivers\E16.8Bit.md` | - | 105 |
| 7.55 | `GS.OS\P8\P8.Drivers\E16.P8` | `docs/source/annotated/GS.OS\P8\P8.Drivers\E16.P8.md` | - | 29 |
| 7.56 | `GS.OS\P8\P8.Drivers\M16.P8` | `docs/source/annotated/GS.OS\P8\P8.Drivers\M16.P8.md` | - | 192 |
| 7.57 | `GS.OS\P8\P8.Drivers\QuitCode.aii` | `docs/source/annotated/GS.OS\P8\P8.Drivers\QuitCode.aii.md` | - | 608 |
| 7.58 | `GS.OS\P8\P8.Drivers\Ram.n` | `docs/source/annotated/GS.OS\P8\P8.Drivers\Ram.n.md` | - | 608 |
| 7.59 | `GS.OS\P8\P8.Drivers\Sel.Alt.n` | `docs/source/annotated/GS.OS\P8\P8.Drivers\Sel.Alt.n.md` | - | 609 |
| 7.60 | `GS.OS\P8\P8.Drivers\Sel.n` | `docs/source/annotated/GS.OS\P8\P8.Drivers\Sel.n.md` | - | 490 |
| 7.61 | `GS.OS\P8\P8.Drivers\TClock.n` | `docs/source/annotated/GS.OS\P8\P8.Drivers\TClock.n.md` | - | 151 |
| 7.62 | `GS.OS\P8\P8.Drivers\XrwTot.n` | `docs/source/annotated/GS.OS\P8\P8.Drivers\XrwTot.n.md` | - | 1261 |
| 7.63 | `GS.OS\P8\clock.patch` | `docs/source/annotated/GS.OS\P8\clock.patch.md` | - | 34 |
## Phase 8: GS.OS Drivers & Net

**Files:** 282 | **Lines:** 258,084

| # | Original Source | Annotation Location | Bank | Lines |
|---|-----------------|---------------------|------|-------|
| 8.01 | `GS.OS\Boot\ProBoot.src` | `docs/source/annotated/GS.OS\Boot\ProBoot.src.md` | - | 1759 |
| 8.02 | `GS.OS\Common\BLaunch.Macros` | `docs/source/annotated/GS.OS\Common\BLaunch.Macros.md` | - | 179 |
| 8.03 | `GS.OS\Common\common.equ.src` | `docs/source/annotated/GS.OS\Common\common.equ.src.md` | - | 715 |
| 8.04 | `GS.OS\Common\common.equ.src.lst` | `docs/source/annotated/GS.OS\Common\common.equ.src.lst.md` | - | 786 |
| 8.05 | `GS.OS\Common\driver.equ.src` | `docs/source/annotated/GS.OS\Common\driver.equ.src.md` | - | 126 |
| 8.06 | `GS.OS\Common\gsos.macros.src` | `docs/source/annotated/GS.OS\Common\gsos.macros.src.md` | - | 1973 |
| 8.07 | `GS.OS\Common\hw.equ.src` | `docs/source/annotated/GS.OS\Common\hw.equ.src.md` | - | 525 |
| 8.08 | `GS.OS\DeskAccessories\GSOS.CDA.src` | `docs/source/annotated/GS.OS\DeskAccessories\GSOS.CDA.src.md` | - | 10371 |
| 8.09 | `GS.OS\DeskAccessories\Makefile` | `docs/source/annotated/GS.OS\DeskAccessories\Makefile.md` | - | 5 |
| 8.10 | `GS.OS\Drivers\ATBoot\ATBoot.aii` | `docs/source/annotated/GS.OS\Drivers\ATBoot\ATBoot.aii.md` | - | 711 |
| 8.11 | `GS.OS\Drivers\ATBoot\Equates` | `docs/source/annotated/GS.OS\Drivers\ATBoot\Equates.md` | - | 555 |
| 8.12 | `GS.OS\Drivers\ATBoot\MakeFile` | `docs/source/annotated/GS.OS\Drivers\ATBoot\MakeFile.md` | - | 11 |
| 8.13 | `GS.OS\Drivers\ATRam\ATPatch\ASP\ATP.Equates.inc` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\ATP.Equates.inc.md` | - | 223 |
| 8.14 | `GS.OS\Drivers\ATRam\ATPatch\ASP\Global.Equates.inc` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\Global.Equates.inc.md` | - | 139 |
| 8.15 | `GS.OS\Drivers\ATRam\ATPatch\ASP\SP.Equates.inc` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\SP.Equates.inc.md` | - | 131 |
| 8.16 | `GS.OS\Drivers\ATRam\ATPatch\ASP\SP_asm.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\SP_asm.aii.md` | - | 131 |
| 8.17 | `GS.OS\Drivers\ATRam\ATPatch\ASP\SP_close.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\SP_close.aii.md` | - | 237 |
| 8.18 | `GS.OS\Drivers\ATRam\ATPatch\ASP\SP_cmd.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\SP_cmd.aii.md` | - | 213 |
| 8.19 | `GS.OS\Drivers\ATRam\ATPatch\ASP\SP_includes.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\SP_includes.aii.md` | - | 215 |
| 8.20 | `GS.OS\Drivers\ATRam\ATPatch\ASP\SP_open.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\SP_open.aii.md` | - | 700 |
| 8.21 | `GS.OS\Drivers\ATRam\ATPatch\ASP\SP_status.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\SP_status.aii.md` | - | 411 |
| 8.22 | `GS.OS\Drivers\ATRam\ATPatch\ASP\SP_vars.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\SP_vars.aii.md` | - | 2966 |
| 8.23 | `GS.OS\Drivers\ATRam\ATPatch\ASP\SP_write.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ASP\SP_write.aii.md` | - | 153 |
| 8.24 | `GS.OS\Drivers\ATRam\ATPatch\ATPatch.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ATPatch.aii.md` | - | 708 |
| 8.25 | `GS.OS\Drivers\ATRam\ATPatch\PAP\PAP.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\PAP\PAP.aii.md` | - | 1627 |
| 8.26 | `GS.OS\Drivers\ATRam\ATPatch\RPM\RPM.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\RPM\RPM.aii.md` | - | 1550 |
| 8.27 | `GS.OS\Drivers\ATRam\ATPatch\ZIP\ZIP.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATPatch\ZIP\ZIP.aii.md` | - | 1017 |
| 8.28 | `GS.OS\Drivers\ATRam\ATStart\ATP.equates` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATStart\ATP.equates.md` | - | 213 |
| 8.29 | `GS.OS\Drivers\ATRam\ATStart\ATStart.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATStart\ATStart.aii.md` | - | 286 |
| 8.30 | `GS.OS\Drivers\ATRam\ATStart\Global.Equates` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATStart\Global.Equates.md` | - | 135 |
| 8.31 | `GS.OS\Drivers\ATRam\ATStart\MakeFile` | `docs/source/annotated/GS.OS\Drivers\ATRam\ATStart\MakeFile.md` | - | 16 |
| 8.32 | `GS.OS\Drivers\ATRam\Header.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\Header.aii.md` | - | 64 |
| 8.33 | `GS.OS\Drivers\ATRam\MakeFile` | `docs/source/annotated/GS.OS\Drivers\ATRam\MakeFile.md` | - | 33 |
| 8.34 | `GS.OS\Drivers\ATRam\PFI\ATP.Equates` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\ATP.Equates.md` | - | 217 |
| 8.35 | `GS.OS\Drivers\ATRam\PFI\Global.Equates` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\Global.Equates.md` | - | 138 |
| 8.36 | `GS.OS\Drivers\ATRam\PFI\PFI.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI.aii.md` | - | 162 |
| 8.37 | `GS.OS\Drivers\ATRam\PFI\PFI_cmds.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_cmds.aii.md` | - | 1751 |
| 8.38 | `GS.OS\Drivers\ATRam\PFI\PFI_cmds2.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_cmds2.aii.md` | - | 1930 |
| 8.39 | `GS.OS\Drivers\ATRam\PFI\PFI_cmds3.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_cmds3.aii.md` | - | 375 |
| 8.40 | `GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs1.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs1.aii.md` | - | 2513 |
| 8.41 | `GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs2.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs2.aii.md` | - | 2713 |
| 8.42 | `GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs3.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs3.aii.md` | - | 2605 |
| 8.43 | `GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs4.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs4.aii.md` | - | 2765 |
| 8.44 | `GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs5.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs5.aii.md` | - | 1312 |
| 8.45 | `GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs6.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_cmdsubs6.aii.md` | - | 914 |
| 8.46 | `GS.OS\Drivers\ATRam\PFI\PFI_equates` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_equates.md` | - | 111 |
| 8.47 | `GS.OS\Drivers\ATRam\PFI\PFI_vars.aii` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\PFI_vars.aii.md` | - | 610 |
| 8.48 | `GS.OS\Drivers\ATRam\PFI\zp.equates` | `docs/source/annotated/GS.OS\Drivers\ATRam\PFI\zp.equates.md` | - | 17 |
| 8.49 | `GS.OS\Drivers\ATRom\ATP_includes.aii` | `docs/source/annotated/GS.OS\Drivers\ATRom\ATP_includes.aii.md` | - | 3823 |
| 8.50 | `GS.OS\Drivers\ATRom\ApTalk.aii` | `docs/source/annotated/GS.OS\Drivers\ATRom\ApTalk.aii.md` | - | 2228 |
| 8.51 | `GS.OS\Drivers\ATRom\MakeFile` | `docs/source/annotated/GS.OS\Drivers\ATRom\MakeFile.md` | - | 12 |
| 8.52 | `GS.OS\Drivers\ATRom\lap_includes.aii` | `docs/source/annotated/GS.OS\Drivers\ATRom\lap_includes.aii.md` | - | 3231 |
| 8.53 | `GS.OS\Drivers\ATalk\AppleTalk.aii` | `docs/source/annotated/GS.OS\Drivers\ATalk\AppleTalk.aii.md` | - | 662 |
| 8.54 | `GS.OS\Drivers\ATalk\Equates` | `docs/source/annotated/GS.OS\Drivers\ATalk\Equates.md` | - | 557 |
| 8.55 | `GS.OS\Drivers\ATalk\Main.aii` | `docs/source/annotated/GS.OS\Drivers\ATalk\Main.aii.md` | - | 607 |
| 8.56 | `GS.OS\Drivers\ATalk\MakeFile` | `docs/source/annotated/GS.OS\Drivers\ATalk\MakeFile.md` | - | 23 |
| 8.57 | `GS.OS\Drivers\ATalk\Others.aii` | `docs/source/annotated/GS.OS\Drivers\ATalk\Others.aii.md` | - | 2008 |
| 8.58 | `GS.OS\Drivers\ATalk\rpm.aii` | `docs/source/annotated/GS.OS\Drivers\ATalk\rpm.aii.md` | - | 822 |
| 8.59 | `GS.OS\Drivers\AppleDisk3.5\AD3.5.cmds` | `docs/source/annotated/GS.OS\Drivers\AppleDisk3.5\AD3.5.cmds.md` | - | 1107 |
| 8.60 | `GS.OS\Drivers\AppleDisk3.5\AD3.5.data` | `docs/source/annotated/GS.OS\Drivers\AppleDisk3.5\AD3.5.data.md` | - | 1008 |
| 8.61 | `GS.OS\Drivers\AppleDisk3.5\AD3.5.directRD` | `docs/source/annotated/GS.OS\Drivers\AppleDisk3.5\AD3.5.directRD.md` | - | 409 |
| 8.62 | `GS.OS\Drivers\AppleDisk3.5\AD3.5.drivsubs` | `docs/source/annotated/GS.OS\Drivers\AppleDisk3.5\AD3.5.drivsubs.md` | - | 823 |
| 8.63 | `GS.OS\Drivers\AppleDisk3.5\AD3.5.main` | `docs/source/annotated/GS.OS\Drivers\AppleDisk3.5\AD3.5.main.md` | - | 1105 |
| 8.64 | `GS.OS\Drivers\AppleDisk3.5\AD3.5.read` | `docs/source/annotated/GS.OS\Drivers\AppleDisk3.5\AD3.5.read.md` | - | 1678 |
| 8.65 | `GS.OS\Drivers\AppleDisk3.5\AD3.5.revhist` | `docs/source/annotated/GS.OS\Drivers\AppleDisk3.5\AD3.5.revhist.md` | - | 191 |
| 8.66 | `GS.OS\Drivers\AppleDisk3.5\Max.Macros` | `docs/source/annotated/GS.OS\Drivers\AppleDisk3.5\Max.Macros.md` | - | 65 |
| 8.67 | `GS.OS\Drivers\AppleDisk3.5\ad3.5.src` | `docs/source/annotated/GS.OS\Drivers\AppleDisk3.5\ad3.5.src.md` | - | 211 |
| 8.68 | `GS.OS\Drivers\AppleDisk5.25\AppleDisk5.25.src` | `docs/source/annotated/GS.OS\Drivers\AppleDisk5.25\AppleDisk5.25.src.md` | - | 5738 |
| 8.69 | `GS.OS\Drivers\AppleDisk5.25\Max.Macros` | `docs/source/annotated/GS.OS\Drivers\AppleDisk5.25\Max.Macros.md` | - | 58 |
| 8.70 | `GS.OS\Drivers\Console.Driver\Console.aii` | `docs/source/annotated/GS.OS\Drivers\Console.Driver\Console.aii.md` | - | 6144 |
| 8.71 | `GS.OS\Drivers\Console.Driver\Direct.Page.aii` | `docs/source/annotated/GS.OS\Drivers\Console.Driver\Direct.Page.aii.md` | - | 24 |
| 8.72 | `GS.OS\Drivers\Console.Driver\New.DRI.Patch` | `docs/source/annotated/GS.OS\Drivers\Console.Driver\New.DRI.Patch.md` | - | 101 |
| 8.73 | `GS.OS\Drivers\Console.Driver\New.Lib.Patch` | `docs/source/annotated/GS.OS\Drivers\Console.Driver\New.Lib.Patch.md` | - | 125 |
| 8.74 | `GS.OS\Drivers\ETalk\ETalk.aii` | `docs/source/annotated/GS.OS\Drivers\ETalk\ETalk.aii.md` | - | 1426 |
| 8.75 | `GS.OS\Drivers\RAM5\ram5.aii` | `docs/source/annotated/GS.OS\Drivers\RAM5\ram5.aii.md` | - | 1450 |
| 8.76 | `GS.OS\Drivers\SCSI.Drivers\SCSI Command Table` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Command Table.md` | - | 2696 |
| 8.77 | `GS.OS\Drivers\SCSI.Drivers\SCSI Driver Mgmt` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Driver Mgmt.md` | - | 7400 |
| 8.78 | `GS.OS\Drivers\SCSI.Drivers\SCSI Driver main` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Driver main.md` | - | 1397 |
| 8.79 | `GS.OS\Drivers\SCSI.Drivers\SCSI Filter close` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Filter close.md` | - | 267 |
| 8.80 | `GS.OS\Drivers\SCSI.Drivers\SCSI Filter control` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Filter control.md` | - | 2091 |
| 8.81 | `GS.OS\Drivers\SCSI.Drivers\SCSI Filter flush` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Filter flush.md` | - | 134 |
| 8.82 | `GS.OS\Drivers\SCSI.Drivers\SCSI Filter open` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Filter open.md` | - | 275 |
| 8.83 | `GS.OS\Drivers\SCSI.Drivers\SCSI Filter read` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Filter read.md` | - | 1039 |
| 8.84 | `GS.OS\Drivers\SCSI.Drivers\SCSI Filter shutdown` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Filter shutdown.md` | - | 400 |
| 8.85 | `GS.OS\Drivers\SCSI.Drivers\SCSI Filter startup` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Filter startup.md` | - | 1588 |
| 8.86 | `GS.OS\Drivers\SCSI.Drivers\SCSI Filter status` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Filter status.md` | - | 2078 |
| 8.87 | `GS.OS\Drivers\SCSI.Drivers\SCSI Filter write` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Filter write.md` | - | 657 |
| 8.88 | `GS.OS\Drivers\SCSI.Drivers\SCSI Get Config` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Get Config.md` | - | 697 |
| 8.89 | `GS.OS\Drivers\SCSI.Drivers\SCSI Get Vol_Disk` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Get Vol_Disk.md` | - | 952 |
| 8.90 | `GS.OS\Drivers\SCSI.Drivers\SCSI Main Driver` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Main Driver.md` | - | 1069 |
| 8.91 | `GS.OS\Drivers\SCSI.Drivers\SCSI Set Config` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Set Config.md` | - | 1102 |
| 8.92 | `GS.OS\Drivers\SCSI.Drivers\SCSI Set Vol_Disk` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSI Set Vol_Disk.md` | - | 896 |
| 8.93 | `GS.OS\Drivers\SCSI.Drivers\SCSICD.Driver.make` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSICD.Driver.make.md` | - | 131 |
| 8.94 | `GS.OS\Drivers\SCSI.Drivers\SCSICD.Equates` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSICD.Equates.md` | - | 558 |
| 8.95 | `GS.OS\Drivers\SCSI.Drivers\SCSIHD.Driver.make` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSIHD.Driver.make.md` | - | 130 |
| 8.96 | `GS.OS\Drivers\SCSI.Drivers\SCSIHD.Equates` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSIHD.Equates.md` | - | 915 |
| 8.97 | `GS.OS\Drivers\SCSI.Drivers\SCSIScanner.Driver.make` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSIScanner.Driver.make.md` | - | 130 |
| 8.98 | `GS.OS\Drivers\SCSI.Drivers\SCSITape.Driver.make` | `docs/source/annotated/GS.OS\Drivers\SCSI.Drivers\SCSITape.Driver.make.md` | - | 131 |
| 8.99 | `GS.OS\Drivers\Slinky\slinky.aii` | `docs/source/annotated/GS.OS\Drivers\Slinky\slinky.aii.md` | - | 1952 |
| 8.100 | `GS.OS\Drivers\UniDisk3.5\Max.Macros` | `docs/source/annotated/GS.OS\Drivers\UniDisk3.5\Max.Macros.md` | - | 65 |
| 8.101 | `GS.OS\Drivers\UniDisk3.5\UniDisk3.5.src` | `docs/source/annotated/GS.OS\Drivers\UniDisk3.5\UniDisk3.5.src.md` | - | 2425 |
| 8.102 | `GS.OS\Loader\DP.a` | `docs/source/annotated/GS.OS\Loader\DP.a.md` | - | 99 |
| 8.103 | `GS.OS\Loader\Data.a` | `docs/source/annotated/GS.OS\Loader\Data.a.md` | - | 102 |
| 8.104 | `GS.OS\Loader\ExpressLoad.a` | `docs/source/annotated/GS.OS\Loader\ExpressLoad.a.md` | - | 6052 |
| 8.105 | `GS.OS\Loader\ExpressLoad\ExpressLoad.Data` | `docs/source/annotated/GS.OS\Loader\ExpressLoad\ExpressLoad.Data.md` | - | 443 |
| 8.106 | `GS.OS\Loader\ExpressLoad\ExpressLoad.Macros` | `docs/source/annotated/GS.OS\Loader\ExpressLoad\ExpressLoad.Macros.md` | - | 27 |
| 8.107 | `GS.OS\Loader\ExpressLoad\ExpressLoad.src` | `docs/source/annotated/GS.OS\Loader\ExpressLoad\ExpressLoad.src.md` | - | 8160 |
| 8.108 | `GS.OS\Loader\ExpressLoad\ProcReloc.DataBankChanged` | `docs/source/annotated/GS.OS\Loader\ExpressLoad\ProcReloc.DataBankChanged.md` | - | 1105 |
| 8.109 | `GS.OS\Loader\Files.a` | `docs/source/annotated/GS.OS\Loader\Files.a.md` | - | 1178 |
| 8.110 | `GS.OS\Loader\Functions.a` | `docs/source/annotated/GS.OS\Loader\Functions.a.md` | - | 1994 |
| 8.111 | `GS.OS\Loader\GSFooter.a` | `docs/source/annotated/GS.OS\Loader\GSFooter.a.md` | - | 35 |
| 8.112 | `GS.OS\Loader\GSHeader.a` | `docs/source/annotated/GS.OS\Loader\GSHeader.a.md` | - | 53 |
| 8.113 | `GS.OS\Loader\Init.Load.a` | `docs/source/annotated/GS.OS\Loader\Init.Load.a.md` | - | 721 |
| 8.114 | `GS.OS\Loader\Jump.a` | `docs/source/annotated/GS.OS\Loader\Jump.a.md` | - | 353 |
| 8.115 | `GS.OS\Loader\Last.a` | `docs/source/annotated/GS.OS\Loader\Last.a.md` | - | 9 |
| 8.116 | `GS.OS\Loader\Loader.Equates` | `docs/source/annotated/GS.OS\Loader\Loader.Equates.md` | - | 437 |
| 8.117 | `GS.OS\Loader\Loader.Macros` | `docs/source/annotated/GS.OS\Loader\Loader.Macros.md` | - | 111 |
| 8.118 | `GS.OS\Loader\Loader.Preamble` | `docs/source/annotated/GS.OS\Loader\Loader.Preamble.md` | - | 8 |
| 8.119 | `GS.OS\Loader\Loader.a` | `docs/source/annotated/GS.OS\Loader\Loader.a.md` | - | 287 |
| 8.120 | `GS.OS\Loader\Misc.a` | `docs/source/annotated/GS.OS\Loader\Misc.a.md` | - | 450 |
| 8.121 | `GS.OS\Loader\Relocation.a` | `docs/source/annotated/GS.OS\Loader\Relocation.a.md` | - | 828 |
| 8.122 | `GS.OS\Loader\Restart.a` | `docs/source/annotated/GS.OS\Loader\Restart.a.md` | - | 581 |
| 8.123 | `GS.OS\Loader\Segments.a` | `docs/source/annotated/GS.OS\Loader\Segments.a.md` | - | 1241 |
| 8.124 | `GS.OS\Loader\Struct.a` | `docs/source/annotated/GS.OS\Loader\Struct.a.md` | - | 1267 |
| 8.125 | `GS.OS\MakeFiles\Make.DOS3.3.FST` | `docs/source/annotated/GS.OS\MakeFiles\Make.DOS3.3.FST.md` | - | 22 |
| 8.126 | `GS.OS\MakeFiles\Make.Scanner.Driver` | `docs/source/annotated/GS.OS\MakeFiles\Make.Scanner.Driver.md` | - | 115 |
| 8.127 | `GS.OS\MakeFiles\Make.Slinky` | `docs/source/annotated/GS.OS\MakeFiles\Make.Slinky.md` | - | 19 |
| 8.128 | `GS.OS\MakeFiles\Make.Tape.Driver` | `docs/source/annotated/GS.OS\MakeFiles\Make.Tape.Driver.md` | - | 115 |
| 8.129 | `GS.OS\MakeFiles\make.ETalk` | `docs/source/annotated/GS.OS\MakeFiles\make.ETalk.md` | - | 44 |
| 8.130 | `GS.OS\MakeFiles\make.ExpressLoad` | `docs/source/annotated/GS.OS\MakeFiles\make.ExpressLoad.md` | - | 16 |
| 8.131 | `GS.OS\MakeFiles\make.MSDos` | `docs/source/annotated/GS.OS\MakeFiles\make.MSDos.md` | - | 50 |
| 8.132 | `GS.OS\MakeFiles\make.QuickConsole` | `docs/source/annotated/GS.OS\MakeFiles\make.QuickConsole.md` | - | 17 |
| 8.133 | `GS.OS\MakeFiles\make.RAM5` | `docs/source/annotated/GS.OS\MakeFiles\make.RAM5.md` | - | 17 |
| 8.134 | `GS.OS\MakeFiles\make.SCCmanager` | `docs/source/annotated/GS.OS\MakeFiles\make.SCCmanager.md` | - | 23 |
| 8.135 | `GS.OS\MakeFiles\make.SCSImanager` | `docs/source/annotated/GS.OS\MakeFiles\make.SCSImanager.md` | - | 134 |
| 8.136 | `GS.OS\MakeFiles\make.ad3.5` | `docs/source/annotated/GS.OS\MakeFiles\make.ad3.5.md` | - | 27 |
| 8.137 | `GS.OS\MakeFiles\make.ad5.25` | `docs/source/annotated/GS.OS\MakeFiles\make.ad5.25.md` | - | 20 |
| 8.138 | `GS.OS\MakeFiles\make.aristotle` | `docs/source/annotated/GS.OS\MakeFiles\make.aristotle.md` | - | 45 |
| 8.139 | `GS.OS\MakeFiles\make.as.fst` | `docs/source/annotated/GS.OS\MakeFiles\make.as.fst.md` | - | 124 |
| 8.140 | `GS.OS\MakeFiles\make.atalk` | `docs/source/annotated/GS.OS\MakeFiles\make.atalk.md` | - | 33 |
| 8.141 | `GS.OS\MakeFiles\make.atboot` | `docs/source/annotated/GS.OS\MakeFiles\make.atboot.md` | - | 23 |
| 8.142 | `GS.OS\MakeFiles\make.atinit` | `docs/source/annotated/GS.OS\MakeFiles\make.atinit.md` | - | 25 |
| 8.143 | `GS.OS\MakeFiles\make.atram` | `docs/source/annotated/GS.OS\MakeFiles\make.atram.md` | - | 99 |
| 8.144 | `GS.OS\MakeFiles\make.atresponder` | `docs/source/annotated/GS.OS\MakeFiles\make.atresponder.md` | - | 23 |
| 8.145 | `GS.OS\MakeFiles\make.atrom` | `docs/source/annotated/GS.OS\MakeFiles\make.atrom.md` | - | 46 |
| 8.146 | `GS.OS\MakeFiles\make.cd.driver` | `docs/source/annotated/GS.OS\MakeFiles\make.cd.driver.md` | - | 115 |
| 8.147 | `GS.OS\MakeFiles\make.char.fst` | `docs/source/annotated/GS.OS\MakeFiles\make.char.fst.md` | - | 15 |
| 8.148 | `GS.OS\MakeFiles\make.console` | `docs/source/annotated/GS.OS\MakeFiles\make.console.md` | - | 33 |
| 8.149 | `GS.OS\MakeFiles\make.error.msg` | `docs/source/annotated/GS.OS\MakeFiles\make.error.msg.md` | - | 7 |
| 8.150 | `GS.OS\MakeFiles\make.hd.driver` | `docs/source/annotated/GS.OS\MakeFiles\make.hd.driver.md` | - | 119 |
| 8.151 | `GS.OS\MakeFiles\make.hfs.fst` | `docs/source/annotated/GS.OS\MakeFiles\make.hfs.fst.md` | - | 14 |
| 8.152 | `GS.OS\MakeFiles\make.hs.fst` | `docs/source/annotated/GS.OS\MakeFiles\make.hs.fst.md` | - | 9 |
| 8.153 | `GS.OS\MakeFiles\make.net.start` | `docs/source/annotated/GS.OS\MakeFiles\make.net.start.md` | - | 90 |
| 8.154 | `GS.OS\MakeFiles\make.os` | `docs/source/annotated/GS.OS\MakeFiles\make.os.md` | - | 284 |
| 8.155 | `GS.OS\MakeFiles\make.p8` | `docs/source/annotated/GS.OS\MakeFiles\make.p8.md` | - | 102 |
| 8.156 | `GS.OS\MakeFiles\make.pascal.fst` | `docs/source/annotated/GS.OS\MakeFiles\make.pascal.fst.md` | - | 11 |
| 8.157 | `GS.OS\MakeFiles\make.pro.fst` | `docs/source/annotated/GS.OS\MakeFiles\make.pro.fst.md` | - | 15 |
| 8.158 | `GS.OS\MakeFiles\make.proboot` | `docs/source/annotated/GS.OS\MakeFiles\make.proboot.md` | - | 8 |
| 8.159 | `GS.OS\MakeFiles\make.quicklogoff` | `docs/source/annotated/GS.OS\MakeFiles\make.quicklogoff.md` | - | 19 |
| 8.160 | `GS.OS\MakeFiles\make.ud3.5` | `docs/source/annotated/GS.OS\MakeFiles\make.ud3.5.md` | - | 26 |
| 8.161 | `GS.OS\NetBoot\ATInit\ATInit.data.aii` | `docs/source/annotated/GS.OS\NetBoot\ATInit\ATInit.data.aii.md` | - | 22 |
| 8.162 | `GS.OS\NetBoot\ATInit\MakeFile` | `docs/source/annotated/GS.OS\NetBoot\ATInit\MakeFile.md` | - | 19 |
| 8.163 | `GS.OS\NetBoot\ATInit\atinit.aii` | `docs/source/annotated/GS.OS\NetBoot\ATInit\atinit.aii.md` | - | 829 |
| 8.164 | `GS.OS\NetBoot\AristotlePatch\Display.0` | `docs/source/annotated/GS.OS\NetBoot\AristotlePatch\Display.0.md` | - | 229 |
| 8.165 | `GS.OS\NetBoot\AristotlePatch\MakeFile` | `docs/source/annotated/GS.OS\NetBoot\AristotlePatch\MakeFile.md` | - | 21 |
| 8.166 | `GS.OS\NetBoot\AristotlePatch\Patch.aii` | `docs/source/annotated/GS.OS\NetBoot\AristotlePatch\Patch.aii.md` | - | 98 |
| 8.167 | `GS.OS\NetBoot\AristotlePatch\main.c` | `docs/source/annotated/GS.OS\NetBoot\AristotlePatch\main.c.md` | - | 99 |
| 8.168 | `GS.OS\NetBoot\Boot\Boot.aii` | `docs/source/annotated/GS.OS\NetBoot\Boot\Boot.aii.md` | - | 432 |
| 8.169 | `GS.OS\NetBoot\Boot\Makefile` | `docs/source/annotated/GS.OS\NetBoot\Boot\Makefile.md` | - | 10 |
| 8.170 | `GS.OS\NetBoot\Console\Strings.aii` | `docs/source/annotated/GS.OS\NetBoot\Console\Strings.aii.md` | - | 497 |
| 8.171 | `GS.OS\NetBoot\Console\cons.macros` | `docs/source/annotated/GS.OS\NetBoot\Console\cons.macros.md` | - | 220 |
| 8.172 | `GS.OS\NetBoot\Console\console.aii` | `docs/source/annotated/GS.OS\NetBoot\Console\console.aii.md` | - | 1902 |
| 8.173 | `GS.OS\NetBoot\Console\console.equates` | `docs/source/annotated/GS.OS\NetBoot\Console\console.equates.md` | - | 132 |
| 8.174 | `GS.OS\NetBoot\Console\input.aii` | `docs/source/annotated/GS.OS\NetBoot\Console\input.aii.md` | - | 1270 |
| 8.175 | `GS.OS\NetBoot\Console\my.macros` | `docs/source/annotated/GS.OS\NetBoot\Console\my.macros.md` | - | 166 |
| 8.176 | `GS.OS\NetBoot\FixDates` | `docs/source/annotated/GS.OS\NetBoot\FixDates.md` | - | 64 |
| 8.177 | `GS.OS\NetBoot\Fizzy\Fizzy.aii` | `docs/source/annotated/GS.OS\NetBoot\Fizzy\Fizzy.aii.md` | - | 944 |
| 8.178 | `GS.OS\NetBoot\Fizzy\Makefile` | `docs/source/annotated/GS.OS\NetBoot\Fizzy\Makefile.md` | - | 10 |
| 8.179 | `GS.OS\NetBoot\IIeBlocks\reloc.aii` | `docs/source/annotated/GS.OS\NetBoot\IIeBlocks\reloc.aii.md` | - | 66 |
| 8.180 | `GS.OS\NetBoot\Installer\Apple2GSInstallerScript.r` | `docs/source/annotated/GS.OS\NetBoot\Installer\Apple2GSInstallerScript.r.md` | - | 510 |
| 8.181 | `GS.OS\NetBoot\Installer\Basic.r` | `docs/source/annotated/GS.OS\NetBoot\Installer\Basic.r.md` | - | 55 |
| 8.182 | `GS.OS\NetBoot\Installer\BootBlocks.r` | `docs/source/annotated/GS.OS\NetBoot\Installer\BootBlocks.r.md` | - | 56 |
| 8.183 | `GS.OS\NetBoot\Installer\Bullwinkle.r` | `docs/source/annotated/GS.OS\NetBoot\Installer\Bullwinkle.r.md` | - | 56 |
| 8.184 | `GS.OS\NetBoot\Installer\CatInfo` | `docs/source/annotated/GS.OS\NetBoot\Installer\CatInfo.md` | - | 0 |
| 8.185 | `GS.OS\NetBoot\Installer\Image.r` | `docs/source/annotated/GS.OS\NetBoot\Installer\Image.r.md` | - | 55 |
| 8.186 | `GS.OS\NetBoot\Installer\P8.r` | `docs/source/annotated/GS.OS\NetBoot\Installer\P8.r.md` | - | 55 |
| 8.187 | `GS.OS\NetBoot\Logon\BootLog16.aii` | `docs/source/annotated/GS.OS\NetBoot\Logon\BootLog16.aii.md` | - | 183 |
| 8.188 | `GS.OS\NetBoot\Logon\BootLog8.aii` | `docs/source/annotated/GS.OS\NetBoot\Logon\BootLog8.aii.md` | - | 245 |
| 8.189 | `GS.OS\NetBoot\Logon\Icon.aii` | `docs/source/annotated/GS.OS\NetBoot\Logon\Icon.aii.md` | - | 158 |
| 8.190 | `GS.OS\NetBoot\Logon\LogApp8.aii` | `docs/source/annotated/GS.OS\NetBoot\Logon\LogApp8.aii.md` | - | 119 |
| 8.191 | `GS.OS\NetBoot\Logon\Logon.Main` | `docs/source/annotated/GS.OS\NetBoot\Logon\Logon.Main.md` | - | 3940 |
| 8.192 | `GS.OS\NetBoot\Logon\Logon16.aii` | `docs/source/annotated/GS.OS\NetBoot\Logon\Logon16.aii.md` | - | 103 |
| 8.193 | `GS.OS\NetBoot\Logon\Logon3.aii` | `docs/source/annotated/GS.OS\NetBoot\Logon\Logon3.aii.md` | - | 104 |
| 8.194 | `GS.OS\NetBoot\Logon\LogonCDA.aii` | `docs/source/annotated/GS.OS\NetBoot\Logon\LogonCDA.aii.md` | - | 126 |
| 8.195 | `GS.OS\NetBoot\Logon\Makefile` | `docs/source/annotated/GS.OS\NetBoot\Logon\Makefile.md` | - | 81 |
| 8.196 | `GS.OS\NetBoot\Logon\des.aii` | `docs/source/annotated/GS.OS\NetBoot\Logon\des.aii.md` | - | 936 |
| 8.197 | `GS.OS\NetBoot\MakeImage\Main.c` | `docs/source/annotated/GS.OS\NetBoot\MakeImage\Main.c.md` | - | 172 |
| 8.198 | `GS.OS\NetBoot\MakeImage\Makefile` | `docs/source/annotated/GS.OS\NetBoot\MakeImage\Makefile.md` | - | 12 |
| 8.199 | `GS.OS\NetBoot\MakeRoom.r` | `docs/source/annotated/GS.OS\NetBoot\MakeRoom.r.md` | - | 41 |
| 8.200 | `GS.OS\NetBoot\Makefile` | `docs/source/annotated/GS.OS\NetBoot\Makefile.md` | - | 272 |
| 8.201 | `GS.OS\NetBoot\NetPrefs\NetPrefs.aii` | `docs/source/annotated/GS.OS\NetBoot\NetPrefs\NetPrefs.aii.md` | - | 337 |
| 8.202 | `GS.OS\NetBoot\NetPrefs\makefile` | `docs/source/annotated/GS.OS\NetBoot\NetPrefs\makefile.md` | - | 6 |
| 8.203 | `GS.OS\NetBoot\QuickLogoff\Makefile` | `docs/source/annotated/GS.OS\NetBoot\QuickLogoff\Makefile.md` | - | 9 |
| 8.204 | `GS.OS\NetBoot\QuickLogoff\Quick.aii` | `docs/source/annotated/GS.OS\NetBoot\QuickLogoff\Quick.aii.md` | - | 122 |
| 8.205 | `GS.OS\NetBoot\Selector\Dispatcher.aii` | `docs/source/annotated/GS.OS\NetBoot\Selector\Dispatcher.aii.md` | - | 493 |
| 8.206 | `GS.OS\NetBoot\Selector\Makefile` | `docs/source/annotated/GS.OS\NetBoot\Selector\Makefile.md` | - | 36 |
| 8.207 | `GS.OS\NetBoot\Selector\Quit.aii` | `docs/source/annotated/GS.OS\NetBoot\Selector\Quit.aii.md` | - | 371 |
| 8.208 | `GS.OS\NetBoot\Selector\Selector.aii` | `docs/source/annotated/GS.OS\NetBoot\Selector\Selector.aii.md` | - | 605 |
| 8.209 | `GS.OS\NetBoot\SpoolerIWEM\BuildSpoolerIWEM` | `docs/source/annotated/GS.OS\NetBoot\SpoolerIWEM\BuildSpoolerIWEM.md` | - | 291 |
| 8.210 | `GS.OS\NetBoot\SpoolerIWEM\Makefile` | `docs/source/annotated/GS.OS\NetBoot\SpoolerIWEM\Makefile.md` | - | 6 |
| 8.211 | `GS.OS\NetBoot\SpoolerIWEM\SpoolerGÇöRead Me` | `docs/source/annotated/GS.OS\NetBoot\SpoolerIWEM\SpoolerGÇöRead Me.md` | - | 4 |
| 8.212 | `GS.OS\NetBoot\SpoolerIWEM\SpoolerIWEM.Src` | `docs/source/annotated/GS.OS\NetBoot\SpoolerIWEM\SpoolerIWEM.Src.md` | - | 2078 |
| 8.213 | `GS.OS\NetBoot\SpoolerIWEM\SpoolerIWEM.r` | `docs/source/annotated/GS.OS\NetBoot\SpoolerIWEM\SpoolerIWEM.r.md` | - | 4 |
| 8.214 | `GS.OS\NetBoot\Start\Makefile` | `docs/source/annotated/GS.OS\NetBoot\Start\Makefile.md` | - | 40 |
| 8.215 | `GS.OS\NetBoot\Start\Start.aii` | `docs/source/annotated/GS.OS\NetBoot\Start\Start.aii.md` | - | 1527 |
| 8.216 | `GS.OS\NetBoot\Start\Start.m` | `docs/source/annotated/GS.OS\NetBoot\Start\Start.m.md` | - | 145 |
| 8.217 | `GS.OS\NetBoot\Start\StartLog.aii` | `docs/source/annotated/GS.OS\NetBoot\Start\StartLog.aii.md` | - | 105 |
| 8.218 | `GS.OS\NetBoot\Stub\Makefile` | `docs/source/annotated/GS.OS\NetBoot\Stub\Makefile.md` | - | 10 |
| 8.219 | `GS.OS\NetBoot\Stub\Stub.aii` | `docs/source/annotated/GS.OS\NetBoot\Stub\Stub.aii.md` | - | 610 |
| 8.220 | `GS.OS\NetBoot\Work\A2e.Blocks` | `docs/source/annotated/GS.OS\NetBoot\Work\A2e.Blocks.md` | - | 433 |
| 8.221 | `GS.OS\NetBoot\build.disk` | `docs/source/annotated/GS.OS\NetBoot\build.disk.md` | - | 183 |
| 8.222 | `GS.OS\OS\BankZero\B00SegR.E.src` | `docs/source/annotated/GS.OS\OS\BankZero\B00SegR.E.src.md` | - | 16 |
| 8.223 | `GS.OS\OS\BankZero\B00segr.s.src` | `docs/source/annotated/GS.OS\OS\BankZero\B00segr.s.src.md` | - | 32 |
| 8.224 | `GS.OS\OS\BankZero\bank0.dispatcher.src` | `docs/source/annotated/GS.OS\OS\BankZero\bank0.dispatcher.src.md` | - | 2128 |
| 8.225 | `GS.OS\OS\CacheManager\Cache.Src` | `docs/source/annotated/GS.OS\OS\CacheManager\Cache.Src.md` | - | 2268 |
| 8.226 | `GS.OS\OS\DeviceDispatcher\BE0Segr.e.Src` | `docs/source/annotated/GS.OS\OS\DeviceDispatcher\BE0Segr.e.Src.md` | - | 16 |
| 8.227 | `GS.OS\OS\DeviceDispatcher\Device.Dispatcher.Src` | `docs/source/annotated/GS.OS\OS\DeviceDispatcher\Device.Dispatcher.Src.md` | - | 8761 |
| 8.228 | `GS.OS\OS\DeviceDispatcher\NewDispatcher.src` | `docs/source/annotated/GS.OS\OS\DeviceDispatcher\NewDispatcher.src.md` | - | 2471 |
| 8.229 | `GS.OS\OS\DeviceDispatcher\be0segr.s.src` | `docs/source/annotated/GS.OS\OS\DeviceDispatcher\be0segr.s.src.md` | - | 32 |
| 8.230 | `GS.OS\OS\ErrorMessages\English.src` | `docs/source/annotated/GS.OS\OS\ErrorMessages\English.src.md` | - | 1465 |
| 8.231 | `GS.OS\OS\GQuit\GQuit.Macros.src` | `docs/source/annotated/GS.OS\OS\GQuit\GQuit.Macros.src.md` | - | 749 |
| 8.232 | `GS.OS\OS\GQuit\GQuit.src` | `docs/source/annotated/GS.OS\OS\GQuit\GQuit.src.md` | - | 10758 |
| 8.233 | `GS.OS\OS\GQuit\MakeSource` | `docs/source/annotated/GS.OS\OS\GQuit\MakeSource.md` | - | 233 |
| 8.234 | `GS.OS\OS\GQuit\MakeSource.c` | `docs/source/annotated/GS.OS\OS\GQuit\MakeSource.c.md` | - | 149 |
| 8.235 | `GS.OS\OS\GQuit\Splash.Screen` | `docs/source/annotated/GS.OS\OS\GQuit\Splash.Screen.md` | - | 22 |
| 8.236 | `GS.OS\OS\GQuit\Splash.Screen.Notes` | `docs/source/annotated/GS.OS\OS\GQuit\Splash.Screen.Notes.md` | - | 60 |
| 8.237 | `GS.OS\OS\InitManager\Init.Data.Src` | `docs/source/annotated/GS.OS\OS\InitManager\Init.Data.Src.md` | - | 364 |
| 8.238 | `GS.OS\OS\InitManager\Init.Equ.Src` | `docs/source/annotated/GS.OS\OS\InitManager\Init.Equ.Src.md` | - | 210 |
| 8.239 | `GS.OS\OS\InitManager\Init1.Src` | `docs/source/annotated/GS.OS\OS\InitManager\Init1.Src.md` | - | 428 |
| 8.240 | `GS.OS\OS\InitManager\Init2.Src` | `docs/source/annotated/GS.OS\OS\InitManager\Init2.Src.md` | - | 3073 |
| 8.241 | `GS.OS\OS\InitManager\Init3.Src` | `docs/source/annotated/GS.OS\OS\InitManager\Init3.Src.md` | - | 3105 |
| 8.242 | `GS.OS\OS\InitManager\Init4.Src` | `docs/source/annotated/GS.OS\OS\InitManager\Init4.Src.md` | - | 930 |
| 8.243 | `GS.OS\OS\SCM\Old SCM history` | `docs/source/annotated/GS.OS\OS\SCM\Old SCM history.md` | - | 441 |
| 8.244 | `GS.OS\OS\SCM\SCM.src` | `docs/source/annotated/GS.OS\OS\SCM\SCM.src.md` | - | 20760 |
| 8.245 | `GS.OS\OS\SCM\Seg.Trace.Src` | `docs/source/annotated/GS.OS\OS\SCM\Seg.Trace.Src.md` | - | 494 |
| 8.246 | `GS.OS\Scripts\Build` | `docs/source/annotated/GS.OS\Scripts\Build.md` | - | 202 |
| 8.247 | `GS.OS\Scripts\Build.Cocoon.GSFiles` | `docs/source/annotated/GS.OS\Scripts\Build.Cocoon.GSFiles.md` | - | 26 |
| 8.248 | `GS.OS\Scripts\CancelActive` | `docs/source/annotated/GS.OS\Scripts\CancelActive.md` | - | 52 |
| 8.249 | `GS.OS\Scripts\CheckInActive` | `docs/source/annotated/GS.OS\Scripts\CheckInActive.md` | - | 61 |
| 8.250 | `GS.OS\Scripts\CheckOutActive` | `docs/source/annotated/GS.OS\Scripts\CheckOutActive.md` | - | 69 |
| 8.251 | `GS.OS\Scripts\GSOSdirectory` | `docs/source/annotated/GS.OS\Scripts\GSOSdirectory.md` | - | 10 |
| 8.252 | `GS.OS\Scripts\GSOSstartup` | `docs/source/annotated/GS.OS\Scripts\GSOSstartup.md` | - | 134 |
| 8.253 | `GS.OS\Scripts\GSOSvariables` | `docs/source/annotated/GS.OS\Scripts\GSOSvariables.md` | - | 52 |
| 8.254 | `GS.OS\Scripts\InstallGSOS` | `docs/source/annotated/GS.OS\Scripts\InstallGSOS.md` | - | 30 |
| 8.255 | `GS.OS\Scripts\UpdateGSOSonSystemDisk` | `docs/source/annotated/GS.OS\Scripts\UpdateGSOSonSystemDisk.md` | - | 24 |
| 8.256 | `GS.OS\Scripts\linkOS` | `docs/source/annotated/GS.OS\Scripts\linkOS.md` | - | 116 |
| 8.257 | `GS.OS\SetupFiles\ATInit\ATInit.aii` | `docs/source/annotated/GS.OS\SetupFiles\ATInit\ATInit.aii.md` | - | 95 |
| 8.258 | `GS.OS\SetupFiles\ATInit\MakeFile` | `docs/source/annotated/GS.OS\SetupFiles\ATInit\MakeFile.md` | - | 17 |
| 8.259 | `GS.OS\SetupFiles\ATResponder\ATResponder.aii` | `docs/source/annotated/GS.OS\SetupFiles\ATResponder\ATResponder.aii.md` | - | 1442 |
| 8.260 | `GS.OS\SetupFiles\ATResponder\MakeFile` | `docs/source/annotated/GS.OS\SetupFiles\ATResponder\MakeFile.md` | - | 12 |
| 8.261 | `GS.OS\SetupFiles\ConsPatch6.0\ConsPatch.aii` | `docs/source/annotated/GS.OS\SetupFiles\ConsPatch6.0\ConsPatch.aii.md` | - | 192 |
| 8.262 | `GS.OS\SetupFiles\ConsPatch6.0\Makefile` | `docs/source/annotated/GS.OS\SetupFiles\ConsPatch6.0\Makefile.md` | - | 5 |
| 8.263 | `GS.OS\SetupFiles\QuickConsole\QuickConsole.aii` | `docs/source/annotated/GS.OS\SetupFiles\QuickConsole\QuickConsole.aii.md` | - | 953 |
| 8.264 | `GS.OS\SupervisoryDrivers\SCCManager\Driver.aii` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCCManager\Driver.aii.md` | - | 1209 |
| 8.265 | `GS.OS\SupervisoryDrivers\SCCManager\Equates` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCCManager\Equates.md` | - | 524 |
| 8.266 | `GS.OS\SupervisoryDrivers\SCCManager\MakeFile` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCCManager\MakeFile.md` | - | 10 |
| 8.267 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\Make.Mgr.list` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\Make.Mgr.list.md` | - | 79 |
| 8.268 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSI.Manager.Make` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSI.Manager.Make.md` | - | 112 |
| 8.269 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Claim.Devs` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Claim.Devs.md` | - | 151 |
| 8.270 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Entry` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Entry.md` | - | 293 |
| 8.271 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Equates` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Equates.md` | - | 1104 |
| 8.272 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Header` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Header.md` | - | 153 |
| 8.273 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.History` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.History.md` | - | 378 |
| 8.274 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.IO.Calls` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.IO.Calls.md` | - | 358 |
| 8.275 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Mgmnt` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Mgmnt.md` | - | 4907 |
| 8.276 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Misc` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Misc.md` | - | 4401 |
| 8.277 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Req.Devs` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Req.Devs.md` | - | 214 |
| 8.278 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Shutdown` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Shutdown.md` | - | 168 |
| 8.279 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Startup` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Startup.md` | - | 136 |
| 8.280 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Variables` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\SCSIM.Variables.md` | - | 165 |
| 8.281 | `GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\scsi.manager.lst` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSI.Manager(1meg)\scsi.manager.lst.md` | - | 10502 |
| 8.282 | `GS.OS\SupervisoryDrivers\SCSIManager\SCSI.Manager.src` | `docs/source/annotated/GS.OS\SupervisoryDrivers\SCSIManager\SCSI.Manager.src.md` | - | 7766 |
## Phase 9: A.U.G Applications

**Files:** 420 | **Lines:** 307,040

| # | Original Source | Annotation Location | Bank | Lines |
|---|-----------------|---------------------|------|-------|
| 9.01 | `A.U.G\ADU\BuildADU` | `docs/source/annotated/A.U.G\ADU\BuildADU.md` | - | 46 |
| 9.02 | `A.U.G\ADU\Changes & To Do` | `docs/source/annotated/A.U.G\ADU\Changes & To Do.md` | - | 3 |
| 9.03 | `A.U.G\ADU\Data.aii` | `docs/source/annotated/A.U.G\ADU\Data.aii.md` | - | 1319 |
| 9.04 | `A.U.G\ADU\Dialog.pii` | `docs/source/annotated/A.U.G\ADU\Dialog.pii.md` | - | 2062 |
| 9.05 | `A.U.G\ADU\Event.pii` | `docs/source/annotated/A.U.G\ADU\Event.pii.md` | - | 175 |
| 9.06 | `A.U.G\ADU\Globals.pii` | `docs/source/annotated/A.U.G\ADU\Globals.pii.md` | - | 629 |
| 9.07 | `A.U.G\ADU\Guts.pii` | `docs/source/annotated/A.U.G\ADU\Guts.pii.md` | - | 947 |
| 9.08 | `A.U.G\ADU\Init.pii` | `docs/source/annotated/A.U.G\ADU\Init.pii.md` | - | 120 |
| 9.09 | `A.U.G\ADU\InitIntfData.pii` | `docs/source/annotated/A.U.G\ADU\InitIntfData.pii.md` | - | 425 |
| 9.10 | `A.U.G\ADU\InitIntfPDOS.pii` | `docs/source/annotated/A.U.G\ADU\InitIntfPDOS.pii.md` | - | 81 |
| 9.11 | `A.U.G\ADU\InitIntfProc.pii` | `docs/source/annotated/A.U.G\ADU\InitIntfProc.pii.md` | - | 303 |
| 9.12 | `A.U.G\ADU\ListMgr.pii` | `docs/source/annotated/A.U.G\ADU\ListMgr.pii.md` | - | 88 |
| 9.13 | `A.U.G\ADU\Menu.pii` | `docs/source/annotated/A.U.G\ADU\Menu.pii.md` | - | 106 |
| 9.14 | `A.U.G\ADU\OS.aii` | `docs/source/annotated/A.U.G\ADU\OS.aii.md` | - | 696 |
| 9.15 | `A.U.G\ADU\Utils.pii` | `docs/source/annotated/A.U.G\ADU\Utils.pii.md` | - | 551 |
| 9.16 | `A.U.G\ADU\adu.rii` | `docs/source/annotated/A.U.G\ADU\adu.rii.md` | - | 326 |
| 9.17 | `A.U.G\ADU\mac.driver` | `docs/source/annotated/A.U.G\ADU\mac.driver.md` | - | 49 |
| 9.18 | `A.U.G\ADU\makefile` | `docs/source/annotated/A.U.G\ADU\makefile.md` | - | 128 |
| 9.19 | `A.U.G\Apple.Bowl\Apple.Bowl` | `docs/source/annotated/A.U.G\Apple.Bowl\Apple.Bowl.md` | - | 0 |
| 9.20 | `A.U.G\Apple.Bowl\AppleBowl.Icon` | `docs/source/annotated/A.U.G\Apple.Bowl\AppleBowl.Icon.md` | - | 3 |
| 9.21 | `A.U.G\Apple.Bowl\Bowl.bas` | `docs/source/annotated/A.U.G\Apple.Bowl\Bowl.bas.md` | - | 786 |
| 9.22 | `A.U.G\Apple.Bowl\Bowl.r` | `docs/source/annotated/A.U.G\Apple.Bowl\Bowl.r.md` | - | 53 |
| 9.23 | `A.U.G\Apple.Bowl\BowlBin.aii` | `docs/source/annotated/A.U.G\Apple.Bowl\BowlBin.aii.md` | - | 297 |
| 9.24 | `A.U.G\Apple.Bowl\Compiler\Basic.p` | `docs/source/annotated/A.U.G\Apple.Bowl\Compiler\Basic.p.md` | - | 26 |
| 9.25 | `A.U.G\Apple.Bowl\Compiler\BasicCom.p` | `docs/source/annotated/A.U.G\Apple.Bowl\Compiler\BasicCom.p.md` | - | 242 |
| 9.26 | `A.U.G\Apple.Bowl\Compiler\BasicLib.aii` | `docs/source/annotated/A.U.G\Apple.Bowl\Compiler\BasicLib.aii.md` | - | 2149 |
| 9.27 | `A.U.G\Apple.Bowl\Compiler\BasicLib.macros` | `docs/source/annotated/A.U.G\Apple.Bowl\Compiler\BasicLib.macros.md` | - | 381 |
| 9.28 | `A.U.G\Apple.Bowl\Compiler\CodeGen.p` | `docs/source/annotated/A.U.G\Apple.Bowl\Compiler\CodeGen.p.md` | - | 1267 |
| 9.29 | `A.U.G\Apple.Bowl\Compiler\Makefile` | `docs/source/annotated/A.U.G\Apple.Bowl\Compiler\Makefile.md` | - | 39 |
| 9.30 | `A.U.G\Apple.Bowl\Compiler\Parser.p` | `docs/source/annotated/A.U.G\Apple.Bowl\Compiler\Parser.p.md` | - | 1412 |
| 9.31 | `A.U.G\Apple.Bowl\Compiler\Scanner.p` | `docs/source/annotated/A.U.G\Apple.Bowl\Compiler\Scanner.p.md` | - | 844 |
| 9.32 | `A.U.G\Apple.Bowl\Compiler\makeout` | `docs/source/annotated/A.U.G\Apple.Bowl\Compiler\makeout.md` | - | 13 |
| 9.33 | `A.U.G\Apple.Bowl\Makefile` | `docs/source/annotated/A.U.G\Apple.Bowl\Makefile.md` | - | 50 |
| 9.34 | `A.U.G\Apple.Bowl\ProgAid.aii` | `docs/source/annotated/A.U.G\Apple.Bowl\ProgAid.aii.md` | - | 834 |
| 9.35 | `A.U.G\Apple.Bowl\Read.Me.r` | `docs/source/annotated/A.U.G\Apple.Bowl\Read.Me.r.md` | - | 31 |
| 9.36 | `A.U.G\Apple.Bowl\Read.Me.txt` | `docs/source/annotated/A.U.G\Apple.Bowl\Read.Me.txt.md` | - | 22 |
| 9.37 | `A.U.G\Apple.Bowl\all.makeout` | `docs/source/annotated/A.U.G\Apple.Bowl\all.makeout.md` | - | 25 |
| 9.38 | `A.U.G\Build.All` | `docs/source/annotated/A.U.G\Build.All.md` | - | 53 |
| 9.39 | `A.U.G\CDRemote\CDRemote.aii` | `docs/source/annotated/A.U.G\CDRemote\CDRemote.aii.md` | - | 2322 |
| 9.40 | `A.U.G\CDRemote\CDRemote.equ` | `docs/source/annotated/A.U.G\CDRemote\CDRemote.equ.md` | - | 77 |
| 9.41 | `A.U.G\CDRemote\GSOSDriver.aii` | `docs/source/annotated/A.U.G\CDRemote\GSOSDriver.aii.md` | - | 1078 |
| 9.42 | `A.U.G\CDRemote\cdremote.make` | `docs/source/annotated/A.U.G\CDRemote\cdremote.make.md` | - | 20 |
| 9.43 | `A.U.G\CDRemote\draw.aii` | `docs/source/annotated/A.U.G\CDRemote\draw.aii.md` | - | 2086 |
| 9.44 | `A.U.G\CDRemote\draw.equ` | `docs/source/annotated/A.U.G\CDRemote\draw.equ.md` | - | 92 |
| 9.45 | `A.U.G\CDRemote\spdriver.aii` | `docs/source/annotated/A.U.G\CDRemote\spdriver.aii.md` | - | 1279 |
| 9.46 | `A.U.G\CloseView\CloseView.equ` | `docs/source/annotated/A.U.G\CloseView\CloseView.equ.md` | - | 177 |
| 9.47 | `A.U.G\CloseView\CloseView.make` | `docs/source/annotated/A.U.G\CloseView\CloseView.make.md` | - | 33 |
| 9.48 | `A.U.G\CloseView\CloseViewII.equ` | `docs/source/annotated/A.U.G\CloseView\CloseViewII.equ.md` | - | 53 |
| 9.49 | `A.U.G\CloseView\Core.aii` | `docs/source/annotated/A.U.G\CloseView\Core.aii.md` | - | 4890 |
| 9.50 | `A.U.G\CloseView\Data.aii` | `docs/source/annotated/A.U.G\CloseView\Data.aii.md` | - | 357 |
| 9.51 | `A.U.G\CloseView\NDA.aii` | `docs/source/annotated/A.U.G\CloseView\NDA.aii.md` | - | 1405 |
| 9.52 | `A.U.G\CloseView\Patches.aii` | `docs/source/annotated/A.U.G\CloseView\Patches.aii.md` | - | 3404 |
| 9.53 | `A.U.G\CloseView\ReleaseNotes` | `docs/source/annotated/A.U.G\CloseView\ReleaseNotes.md` | - | 16 |
| 9.54 | `A.U.G\CtlPanel\AppleShareCDEV\AppleShare` | `docs/source/annotated/A.U.G\CtlPanel\AppleShareCDEV\AppleShare.md` | - | 0 |
| 9.55 | `A.U.G\CtlPanel\AppleShareCDEV\AppleShare.aii` | `docs/source/annotated/A.U.G\CtlPanel\AppleShareCDEV\AppleShare.aii.md` | - | 6966 |
| 9.56 | `A.U.G\CtlPanel\AppleShareCDEV\AppleShare.r` | `docs/source/annotated/A.U.G\CtlPanel\AppleShareCDEV\AppleShare.r.md` | - | 1285 |
| 9.57 | `A.U.G\CtlPanel\AppleShareCDEV\AppleShareEqu.aii` | `docs/source/annotated/A.U.G\CtlPanel\AppleShareCDEV\AppleShareEqu.aii.md` | - | 519 |
| 9.58 | `A.U.G\CtlPanel\AppleShareCDEV\AutoLogon.aii` | `docs/source/annotated/A.U.G\CtlPanel\AppleShareCDEV\AutoLogon.aii.md` | - | 701 |
| 9.59 | `A.U.G\CtlPanel\AppleShareCDEV\DES.aii` | `docs/source/annotated/A.U.G\CtlPanel\AppleShareCDEV\DES.aii.md` | - | 1002 |
| 9.60 | `A.U.G\CtlPanel\AppleShareCDEV\MakeFile` | `docs/source/annotated/A.U.G\CtlPanel\AppleShareCDEV\MakeFile.md` | - | 80 |
| 9.61 | `A.U.G\CtlPanel\AppleShareCDEV\globals.aii` | `docs/source/annotated/A.U.G\CtlPanel\AppleShareCDEV\globals.aii.md` | - | 378 |
| 9.62 | `A.U.G\CtlPanel\BuildEverything` | `docs/source/annotated/A.U.G\CtlPanel\BuildEverything.md` | - | 86 |
| 9.63 | `A.U.G\CtlPanel\CtlPanelIntfs\CDEVMgr.pii` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelIntfs\CDEVMgr.pii.md` | - | 487 |
| 9.64 | `A.U.G\CtlPanel\CtlPanelIntfs\CDEVMgrData.aii` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelIntfs\CDEVMgrData.aii.md` | - | 60 |
| 9.65 | `A.U.G\CtlPanel\CtlPanelIntfs\NewControls.h` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelIntfs\NewControls.h.md` | - | 215 |
| 9.66 | `A.U.G\CtlPanel\CtlPanelIntfs\NewInterface.h` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelIntfs\NewInterface.h.md` | - | 83 |
| 9.67 | `A.U.G\CtlPanel\CtlPanelIntfs\NewInterface.pii` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelIntfs\NewInterface.pii.md` | - | 135 |
| 9.68 | `A.U.G\CtlPanel\CtlPanelIntfs\RESMGR.H` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelIntfs\RESMGR.H.md` | - | 82 |
| 9.69 | `A.U.G\CtlPanel\CtlPanelIntfs\ResMgr.pii` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelIntfs\ResMgr.pii.md` | - | 82 |
| 9.70 | `A.U.G\CtlPanel\CtlPanelNDA\ControlPanel.NDA.res` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelNDA\ControlPanel.NDA.res.md` | - | 0 |
| 9.71 | `A.U.G\CtlPanel\CtlPanelNDA\CtlPanel.NDA` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelNDA\CtlPanel.NDA.md` | - | 174 |
| 9.72 | `A.U.G\CtlPanel\CtlPanelNDA\CtlPanel.aii` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelNDA\CtlPanel.aii.md` | - | 8044 |
| 9.73 | `A.U.G\CtlPanel\CtlPanelNDA\CtlPanel.makeout` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelNDA\CtlPanel.makeout.md` | - | 1 |
| 9.74 | `A.U.G\CtlPanel\CtlPanelNDA\CtlPanel.rez` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelNDA\CtlPanel.rez.md` | - | 323 |
| 9.75 | `A.U.G\CtlPanel\CtlPanelNDA\cbp.aii` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelNDA\cbp.aii.md` | - | 316 |
| 9.76 | `A.U.G\CtlPanel\CtlPanelNDA\makefile` | `docs/source/annotated/A.U.G\CtlPanel\CtlPanelNDA\makefile.md` | - | 27 |
| 9.77 | `A.U.G\CtlPanel\DirectConnectCDEV\ASPCalls.c` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\ASPCalls.c.md` | - | 5 |
| 9.78 | `A.U.G\CtlPanel\DirectConnectCDEV\ASPDefs.h` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\ASPDefs.h.md` | - | 5 |
| 9.79 | `A.U.G\CtlPanel\DirectConnectCDEV\DIRECTCONNECT.R` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\DIRECTCONNECT.R.md` | - | 79 |
| 9.80 | `A.U.G\CtlPanel\DirectConnectCDEV\DirectConnect.c` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\DirectConnect.c.md` | - | 5 |
| 9.81 | `A.U.G\CtlPanel\DirectConnectCDEV\DirectConnectDefs.h` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\DirectConnectDefs.h.md` | - | 5 |
| 9.82 | `A.U.G\CtlPanel\DirectConnectCDEV\ErrorHandling.c` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\ErrorHandling.c.md` | - | 5 |
| 9.83 | `A.U.G\CtlPanel\DirectConnectCDEV\GSOS.c` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\GSOS.c.md` | - | 5 |
| 9.84 | `A.U.G\CtlPanel\DirectConnectCDEV\GSOS.h` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\GSOS.h.md` | - | 5 |
| 9.85 | `A.U.G\CtlPanel\DirectConnectCDEV\LIST.H` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\LIST.H.md` | - | 5 |
| 9.86 | `A.U.G\CtlPanel\DirectConnectCDEV\MakeFile` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\MakeFile.md` | - | 27 |
| 9.87 | `A.U.G\CtlPanel\DirectConnectCDEV\NewControls.h` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\NewControls.h.md` | - | 5 |
| 9.88 | `A.U.G\CtlPanel\DirectConnectCDEV\NewInterface.h` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\NewInterface.h.md` | - | 5 |
| 9.89 | `A.U.G\CtlPanel\DirectConnectCDEV\RESMGR.H` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\RESMGR.H.md` | - | 5 |
| 9.90 | `A.U.G\CtlPanel\DirectConnectCDEV\TYPES.H` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\TYPES.H.md` | - | 5 |
| 9.91 | `A.U.G\CtlPanel\DirectConnectCDEV\dc.aii` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\dc.aii.md` | - | 1497 |
| 9.92 | `A.U.G\CtlPanel\DirectConnectCDEV\myConstants.h` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\myConstants.h.md` | - | 5 |
| 9.93 | `A.U.G\CtlPanel\DirectConnectCDEV\myglobals.c` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\myglobals.c.md` | - | 5 |
| 9.94 | `A.U.G\CtlPanel\DirectConnectCDEV\sul.aii` | `docs/source/annotated/A.U.G\CtlPanel\DirectConnectCDEV\sul.aii.md` | - | 145 |
| 9.95 | `A.U.G\CtlPanel\FolderPrivCDEV\CDev.h` | `docs/source/annotated/A.U.G\CtlPanel\FolderPrivCDEV\CDev.h.md` | - | 43 |
| 9.96 | `A.U.G\CtlPanel\FolderPrivCDEV\FolderPriv.c` | `docs/source/annotated/A.U.G\CtlPanel\FolderPrivCDEV\FolderPriv.c.md` | - | 630 |
| 9.97 | `A.U.G\CtlPanel\FolderPrivCDEV\FolderPriv.r` | `docs/source/annotated/A.U.G\CtlPanel\FolderPrivCDEV\FolderPriv.r.md` | - | 570 |
| 9.98 | `A.U.G\CtlPanel\FolderPrivCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\FolderPrivCDEV\makefile.md` | - | 35 |
| 9.99 | `A.U.G\CtlPanel\FolderPrivCDEV\rDefs.h` | `docs/source/annotated/A.U.G\CtlPanel\FolderPrivCDEV\rDefs.h.md` | - | 38 |
| 9.100 | `A.U.G\CtlPanel\GeneralCDEV\General.pii` | `docs/source/annotated/A.U.G\CtlPanel\GeneralCDEV\General.pii.md` | - | 1 |
| 9.101 | `A.U.G\CtlPanel\GeneralCDEV\General.r` | `docs/source/annotated/A.U.G\CtlPanel\GeneralCDEV\General.r.md` | - | 84 |
| 9.102 | `A.U.G\CtlPanel\GeneralCDEV\GeneralData.aii` | `docs/source/annotated/A.U.G\CtlPanel\GeneralCDEV\GeneralData.aii.md` | - | 609 |
| 9.103 | `A.U.G\CtlPanel\GeneralCDEV\general.aii` | `docs/source/annotated/A.U.G\CtlPanel\GeneralCDEV\general.aii.md` | - | 743 |
| 9.104 | `A.U.G\CtlPanel\GeneralCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\GeneralCDEV\makefile.md` | - | 28 |
| 9.105 | `A.U.G\CtlPanel\KeyboardCDEV\Keyboard.pii` | `docs/source/annotated/A.U.G\CtlPanel\KeyboardCDEV\Keyboard.pii.md` | - | 1 |
| 9.106 | `A.U.G\CtlPanel\KeyboardCDEV\Keyboard.r` | `docs/source/annotated/A.U.G\CtlPanel\KeyboardCDEV\Keyboard.r.md` | - | 86 |
| 9.107 | `A.U.G\CtlPanel\KeyboardCDEV\KeyboardData.aii` | `docs/source/annotated/A.U.G\CtlPanel\KeyboardCDEV\KeyboardData.aii.md` | - | 412 |
| 9.108 | `A.U.G\CtlPanel\KeyboardCDEV\keyboard.aii` | `docs/source/annotated/A.U.G\CtlPanel\KeyboardCDEV\keyboard.aii.md` | - | 386 |
| 9.109 | `A.U.G\CtlPanel\KeyboardCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\KeyboardCDEV\makefile.md` | - | 27 |
| 9.110 | `A.U.G\CtlPanel\LogonCDEV\ASPCalls.c` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\ASPCalls.c.md` | - | 539 |
| 9.111 | `A.U.G\CtlPanel\LogonCDEV\ASPDefs.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\ASPDefs.h.md` | - | 468 |
| 9.112 | `A.U.G\CtlPanel\LogonCDEV\AlphaSort.aii` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\AlphaSort.aii.md` | - | 99 |
| 9.113 | `A.U.G\CtlPanel\LogonCDEV\AppleShare.r` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\AppleShare.r.md` | - | 82 |
| 9.114 | `A.U.G\CtlPanel\LogonCDEV\Appleshare.c` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\Appleshare.c.md` | - | 1322 |
| 9.115 | `A.U.G\CtlPanel\LogonCDEV\AppleshareDefs.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\AppleshareDefs.h.md` | - | 281 |
| 9.116 | `A.U.G\CtlPanel\LogonCDEV\AutoLogon.c` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\AutoLogon.c.md` | - | 550 |
| 9.117 | `A.U.G\CtlPanel\LogonCDEV\AutoLogonDefs.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\AutoLogonDefs.h.md` | - | 71 |
| 9.118 | `A.U.G\CtlPanel\LogonCDEV\DES.aii` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\DES.aii.md` | - | 992 |
| 9.119 | `A.U.G\CtlPanel\LogonCDEV\Dialog1.c` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\Dialog1.c.md` | - | 786 |
| 9.120 | `A.U.G\CtlPanel\LogonCDEV\Dialog1Defs.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\Dialog1Defs.h.md` | - | 177 |
| 9.121 | `A.U.G\CtlPanel\LogonCDEV\Dialog2.c` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\Dialog2.c.md` | - | 1997 |
| 9.122 | `A.U.G\CtlPanel\LogonCDEV\Dialog2Defs.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\Dialog2Defs.h.md` | - | 142 |
| 9.123 | `A.U.G\CtlPanel\LogonCDEV\ErrorHandling.c` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\ErrorHandling.c.md` | - | 154 |
| 9.124 | `A.U.G\CtlPanel\LogonCDEV\GSOS.c` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\GSOS.c.md` | - | 310 |
| 9.125 | `A.U.G\CtlPanel\LogonCDEV\GSOS.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\GSOS.h.md` | - | 560 |
| 9.126 | `A.U.G\CtlPanel\LogonCDEV\LIST.H` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\LIST.H.md` | - | 114 |
| 9.127 | `A.U.G\CtlPanel\LogonCDEV\MakeFile` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\MakeFile.md` | - | 160 |
| 9.128 | `A.U.G\CtlPanel\LogonCDEV\NewControls.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\NewControls.h.md` | - | 197 |
| 9.129 | `A.U.G\CtlPanel\LogonCDEV\NewInterface.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\NewInterface.h.md` | - | 74 |
| 9.130 | `A.U.G\CtlPanel\LogonCDEV\PasswordDefs.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\PasswordDefs.h.md` | - | 104 |
| 9.131 | `A.U.G\CtlPanel\LogonCDEV\PasswordDialog.c` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\PasswordDialog.c.md` | - | 329 |
| 9.132 | `A.U.G\CtlPanel\LogonCDEV\RESMGR.H` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\RESMGR.H.md` | - | 82 |
| 9.133 | `A.U.G\CtlPanel\LogonCDEV\TYPES.H` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\TYPES.H.md` | - | 103 |
| 9.134 | `A.U.G\CtlPanel\LogonCDEV\VolumePassword.c` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\VolumePassword.c.md` | - | 103 |
| 9.135 | `A.U.G\CtlPanel\LogonCDEV\VolumePasswordDefs.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\VolumePasswordDefs.h.md` | - | 92 |
| 9.136 | `A.U.G\CtlPanel\LogonCDEV\cmail.aii` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\cmail.aii.md` | - | 188 |
| 9.137 | `A.U.G\CtlPanel\LogonCDEV\myConstants.h` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\myConstants.h.md` | - | 98 |
| 9.138 | `A.U.G\CtlPanel\LogonCDEV\myglobals.c` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\myglobals.c.md` | - | 20 |
| 9.139 | `A.U.G\CtlPanel\LogonCDEV\ple.aii` | `docs/source/annotated/A.U.G\CtlPanel\LogonCDEV\ple.aii.md` | - | 289 |
| 9.140 | `A.U.G\CtlPanel\MIDICDEV\MakeFile` | `docs/source/annotated/A.U.G\CtlPanel\MIDICDEV\MakeFile.md` | - | 27 |
| 9.141 | `A.U.G\CtlPanel\MIDICDEV\commonmacros.h` | `docs/source/annotated/A.U.G\CtlPanel\MIDICDEV\commonmacros.h.md` | - | 133 |
| 9.142 | `A.U.G\CtlPanel\MIDICDEV\midi.aii` | `docs/source/annotated/A.U.G\CtlPanel\MIDICDEV\midi.aii.md` | - | 1386 |
| 9.143 | `A.U.G\CtlPanel\MIDICDEV\midi.r` | `docs/source/annotated/A.U.G\CtlPanel\MIDICDEV\midi.r.md` | - | 76 |
| 9.144 | `A.U.G\CtlPanel\MIDICDEV\sul.aii` | `docs/source/annotated/A.U.G\CtlPanel\MIDICDEV\sul.aii.md` | - | 146 |
| 9.145 | `A.U.G\CtlPanel\ModemCDEV\Modem.pii` | `docs/source/annotated/A.U.G\CtlPanel\ModemCDEV\Modem.pii.md` | - | 1 |
| 9.146 | `A.U.G\CtlPanel\ModemCDEV\Modem.r` | `docs/source/annotated/A.U.G\CtlPanel\ModemCDEV\Modem.r.md` | - | 78 |
| 9.147 | `A.U.G\CtlPanel\ModemCDEV\ModemData.aii` | `docs/source/annotated/A.U.G\CtlPanel\ModemCDEV\ModemData.aii.md` | - | 506 |
| 9.148 | `A.U.G\CtlPanel\ModemCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\ModemCDEV\makefile.md` | - | 33 |
| 9.149 | `A.U.G\CtlPanel\ModemCDEV\modem.aii` | `docs/source/annotated/A.U.G\CtlPanel\ModemCDEV\modem.aii.md` | - | 595 |
| 9.150 | `A.U.G\CtlPanel\MonitorCDEV\Monitor.aii` | `docs/source/annotated/A.U.G\CtlPanel\MonitorCDEV\Monitor.aii.md` | - | 476 |
| 9.151 | `A.U.G\CtlPanel\MonitorCDEV\Monitor.map` | `docs/source/annotated/A.U.G\CtlPanel\MonitorCDEV\Monitor.map.md` | - | 34 |
| 9.152 | `A.U.G\CtlPanel\MonitorCDEV\Monitor.pii` | `docs/source/annotated/A.U.G\CtlPanel\MonitorCDEV\Monitor.pii.md` | - | 98 |
| 9.153 | `A.U.G\CtlPanel\MonitorCDEV\Monitor.r` | `docs/source/annotated/A.U.G\CtlPanel\MonitorCDEV\Monitor.r.md` | - | 83 |
| 9.154 | `A.U.G\CtlPanel\MonitorCDEV\MonitorData.aii` | `docs/source/annotated/A.U.G\CtlPanel\MonitorCDEV\MonitorData.aii.md` | - | 351 |
| 9.155 | `A.U.G\CtlPanel\MonitorCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\MonitorCDEV\makefile.md` | - | 24 |
| 9.156 | `A.U.G\CtlPanel\NamerCDEV\MakeFile` | `docs/source/annotated/A.U.G\CtlPanel\NamerCDEV\MakeFile.md` | - | 41 |
| 9.157 | `A.U.G\CtlPanel\NamerCDEV\namer` | `docs/source/annotated/A.U.G\CtlPanel\NamerCDEV\namer.md` | - | 0 |
| 9.158 | `A.U.G\CtlPanel\NamerCDEV\namer.aii` | `docs/source/annotated/A.U.G\CtlPanel\NamerCDEV\namer.aii.md` | - | 2184 |
| 9.159 | `A.U.G\CtlPanel\NamerCDEV\namer.r` | `docs/source/annotated/A.U.G\CtlPanel\NamerCDEV\namer.r.md` | - | 80 |
| 9.160 | `A.U.G\CtlPanel\NamerCDEV\namerdata.aii` | `docs/source/annotated/A.U.G\CtlPanel\NamerCDEV\namerdata.aii.md` | - | 461 |
| 9.161 | `A.U.G\CtlPanel\NamerCDEV\netprinter.h` | `docs/source/annotated/A.U.G\CtlPanel\NamerCDEV\netprinter.h.md` | - | 281 |
| 9.162 | `A.U.G\CtlPanel\NamerCDEV\ple.aii` | `docs/source/annotated/A.U.G\CtlPanel\NamerCDEV\ple.aii.md` | - | 8 |
| 9.163 | `A.U.G\CtlPanel\NamerCDEV\rename.aii` | `docs/source/annotated/A.U.G\CtlPanel\NamerCDEV\rename.aii.md` | - | 812 |
| 9.164 | `A.U.G\CtlPanel\NamerCDEV\sul.aii` | `docs/source/annotated/A.U.G\CtlPanel\NamerCDEV\sul.aii.md` | - | 143 |
| 9.165 | `A.U.G\CtlPanel\NetPrinterCDEV\MakeFile` | `docs/source/annotated/A.U.G\CtlPanel\NetPrinterCDEV\MakeFile.md` | - | 46 |
| 9.166 | `A.U.G\CtlPanel\NetPrinterCDEV\NetPrinter` | `docs/source/annotated/A.U.G\CtlPanel\NetPrinterCDEV\NetPrinter.md` | - | 0 |
| 9.167 | `A.U.G\CtlPanel\NetPrinterCDEV\emulator.aii` | `docs/source/annotated/A.U.G\CtlPanel\NetPrinterCDEV\emulator.aii.md` | - | 626 |
| 9.168 | `A.U.G\CtlPanel\NetPrinterCDEV\netdata.aii` | `docs/source/annotated/A.U.G\CtlPanel\NetPrinterCDEV\netdata.aii.md` | - | 691 |
| 9.169 | `A.U.G\CtlPanel\NetPrinterCDEV\netprinter.aii` | `docs/source/annotated/A.U.G\CtlPanel\NetPrinterCDEV\netprinter.aii.md` | - | 3452 |
| 9.170 | `A.U.G\CtlPanel\NetPrinterCDEV\netprinter.h` | `docs/source/annotated/A.U.G\CtlPanel\NetPrinterCDEV\netprinter.h.md` | - | 281 |
| 9.171 | `A.U.G\CtlPanel\NetPrinterCDEV\netprinter.r` | `docs/source/annotated/A.U.G\CtlPanel\NetPrinterCDEV\netprinter.r.md` | - | 81 |
| 9.172 | `A.U.G\CtlPanel\NetPrinterCDEV\ple.aii` | `docs/source/annotated/A.U.G\CtlPanel\NetPrinterCDEV\ple.aii.md` | - | 6 |
| 9.173 | `A.U.G\CtlPanel\NetPrinterCDEV\sul.aii` | `docs/source/annotated/A.U.G\CtlPanel\NetPrinterCDEV\sul.aii.md` | - | 143 |
| 9.174 | `A.U.G\CtlPanel\NetworkCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\NetworkCDEV\makefile.md` | - | 30 |
| 9.175 | `A.U.G\CtlPanel\NetworkCDEV\network` | `docs/source/annotated/A.U.G\CtlPanel\NetworkCDEV\network.md` | - | 0 |
| 9.176 | `A.U.G\CtlPanel\NetworkCDEV\network.Load` | `docs/source/annotated/A.U.G\CtlPanel\NetworkCDEV\network.Load.md` | - | 12 |
| 9.177 | `A.U.G\CtlPanel\NetworkCDEV\network.aii` | `docs/source/annotated/A.U.G\CtlPanel\NetworkCDEV\network.aii.md` | - | 582 |
| 9.178 | `A.U.G\CtlPanel\NetworkCDEV\network.h` | `docs/source/annotated/A.U.G\CtlPanel\NetworkCDEV\network.h.md` | - | 150 |
| 9.179 | `A.U.G\CtlPanel\NetworkCDEV\network.r` | `docs/source/annotated/A.U.G\CtlPanel\NetworkCDEV\network.r.md` | - | 89 |
| 9.180 | `A.U.G\CtlPanel\NetworkCDEV\networkdata.aii` | `docs/source/annotated/A.U.G\CtlPanel\NetworkCDEV\networkdata.aii.md` | - | 457 |
| 9.181 | `A.U.G\CtlPanel\NetworkCDEV\ple.aii` | `docs/source/annotated/A.U.G\CtlPanel\NetworkCDEV\ple.aii.md` | - | 276 |
| 9.182 | `A.U.G\CtlPanel\PrinterCDEV\Printer.pii` | `docs/source/annotated/A.U.G\CtlPanel\PrinterCDEV\Printer.pii.md` | - | 1 |
| 9.183 | `A.U.G\CtlPanel\PrinterCDEV\Printer.r` | `docs/source/annotated/A.U.G\CtlPanel\PrinterCDEV\Printer.r.md` | - | 80 |
| 9.184 | `A.U.G\CtlPanel\PrinterCDEV\PrinterData.aii` | `docs/source/annotated/A.U.G\CtlPanel\PrinterCDEV\PrinterData.aii.md` | - | 504 |
| 9.185 | `A.U.G\CtlPanel\PrinterCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\PrinterCDEV\makefile.md` | - | 33 |
| 9.186 | `A.U.G\CtlPanel\PrinterCDEV\printer.aii` | `docs/source/annotated/A.U.G\CtlPanel\PrinterCDEV\printer.aii.md` | - | 529 |
| 9.187 | `A.U.G\CtlPanel\RamDiskCDEV\RAMDisk.r` | `docs/source/annotated/A.U.G\CtlPanel\RamDiskCDEV\RAMDisk.r.md` | - | 80 |
| 9.188 | `A.U.G\CtlPanel\RamDiskCDEV\RamDisk.aii` | `docs/source/annotated/A.U.G\CtlPanel\RamDiskCDEV\RamDisk.aii.md` | - | 1023 |
| 9.189 | `A.U.G\CtlPanel\RamDiskCDEV\RamDisk.pii` | `docs/source/annotated/A.U.G\CtlPanel\RamDiskCDEV\RamDisk.pii.md` | - | 1 |
| 9.190 | `A.U.G\CtlPanel\RamDiskCDEV\RamDiskData.aii` | `docs/source/annotated/A.U.G\CtlPanel\RamDiskCDEV\RamDiskData.aii.md` | - | 257 |
| 9.191 | `A.U.G\CtlPanel\RamDiskCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\RamDiskCDEV\makefile.md` | - | 27 |
| 9.192 | `A.U.G\CtlPanel\RamDiskCDEV\ramdisk` | `docs/source/annotated/A.U.G\CtlPanel\RamDiskCDEV\ramdisk.md` | - | 0 |
| 9.193 | `A.U.G\CtlPanel\Release Notes.CtlPanel` | `docs/source/annotated/A.U.G\CtlPanel\Release Notes.CtlPanel.md` | - | 32 |
| 9.194 | `A.U.G\CtlPanel\SetStartCDEV\CDevIntf.p` | `docs/source/annotated/A.U.G\CtlPanel\SetStartCDEV\CDevIntf.p.md` | - | 45 |
| 9.195 | `A.U.G\CtlPanel\SetStartCDEV\OpenFile.aii` | `docs/source/annotated/A.U.G\CtlPanel\SetStartCDEV\OpenFile.aii.md` | - | 91 |
| 9.196 | `A.U.G\CtlPanel\SetStartCDEV\SetStart` | `docs/source/annotated/A.U.G\CtlPanel\SetStartCDEV\SetStart.md` | - | 0 |
| 9.197 | `A.U.G\CtlPanel\SetStartCDEV\SetStart.aii` | `docs/source/annotated/A.U.G\CtlPanel\SetStartCDEV\SetStart.aii.md` | - | 1724 |
| 9.198 | `A.U.G\CtlPanel\SetStartCDEV\SetStart.mac` | `docs/source/annotated/A.U.G\CtlPanel\SetStartCDEV\SetStart.mac.md` | - | 372 |
| 9.199 | `A.U.G\CtlPanel\SetStartCDEV\SetStart.p` | `docs/source/annotated/A.U.G\CtlPanel\SetStartCDEV\SetStart.p.md` | - | 241 |
| 9.200 | `A.U.G\CtlPanel\SetStartCDEV\SetStart.r` | `docs/source/annotated/A.U.G\CtlPanel\SetStartCDEV\SetStart.r.md` | - | 291 |
| 9.201 | `A.U.G\CtlPanel\SetStartCDEV\Startup.Aii` | `docs/source/annotated/A.U.G\CtlPanel\SetStartCDEV\Startup.Aii.md` | - | 151 |
| 9.202 | `A.U.G\CtlPanel\SetStartCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\SetStartCDEV\makefile.md` | - | 55 |
| 9.203 | `A.U.G\CtlPanel\SetStartCDEV\setstart.map` | `docs/source/annotated/A.U.G\CtlPanel\SetStartCDEV\setstart.map.md` | - | 28 |
| 9.204 | `A.U.G\CtlPanel\SlotsCDEV\Slots.pii` | `docs/source/annotated/A.U.G\CtlPanel\SlotsCDEV\Slots.pii.md` | - | 332 |
| 9.205 | `A.U.G\CtlPanel\SlotsCDEV\Slots.r` | `docs/source/annotated/A.U.G\CtlPanel\SlotsCDEV\Slots.r.md` | - | 82 |
| 9.206 | `A.U.G\CtlPanel\SlotsCDEV\SlotsData.aii` | `docs/source/annotated/A.U.G\CtlPanel\SlotsCDEV\SlotsData.aii.md` | - | 465 |
| 9.207 | `A.U.G\CtlPanel\SlotsCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\SlotsCDEV\makefile.md` | - | 43 |
| 9.208 | `A.U.G\CtlPanel\SoundCDEV\ReqProc.Load` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\ReqProc.Load.md` | - | 41 |
| 9.209 | `A.U.G\CtlPanel\SoundCDEV\ReqProc.aii` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\ReqProc.aii.md` | - | 2168 |
| 9.210 | `A.U.G\CtlPanel\SoundCDEV\SOUND` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\SOUND.md` | - | 0 |
| 9.211 | `A.U.G\CtlPanel\SoundCDEV\Sound.pii` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sound.pii.md` | - | 2 |
| 9.212 | `A.U.G\CtlPanel\SoundCDEV\Sound.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sound.r.md` | - | 453 |
| 9.213 | `A.U.G\CtlPanel\SoundCDEV\SoundData.aii` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\SoundData.aii.md` | - | 49 |
| 9.214 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Ahh.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Ahh.r.md` | - | 986 |
| 9.215 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Chirp.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Chirp.r.md` | - | 346 |
| 9.216 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Clavichord.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Clavichord.r.md` | - | 1155 |
| 9.217 | `A.U.G\CtlPanel\SoundCDEV\Sounds\DoorBell.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\DoorBell.r.md` | - | 1030 |
| 9.218 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Droplet.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Droplet.r.md` | - | 299 |
| 9.219 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Eastern.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Eastern.r.md` | - | 731 |
| 9.220 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Frog.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Frog.r.md` | - | 339 |
| 9.221 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Guitar.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Guitar.r.md` | - | 1154 |
| 9.222 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Lore.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Lore.r.md` | - | 1658 |
| 9.223 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Makefile` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Makefile.md` | - | 22 |
| 9.224 | `A.U.G\CtlPanel\SoundCDEV\Sounds\PipeOrgan.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\PipeOrgan.r.md` | - | 1070 |
| 9.225 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Quack.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Quack.r.md` | - | 138 |
| 9.226 | `A.U.G\CtlPanel\SoundCDEV\Sounds\SimpleBeep.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\SimpleBeep.r.md` | - | 151 |
| 9.227 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Sosumi.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Sosumi.r.md` | - | 436 |
| 9.228 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Swish.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Swish.r.md` | - | 408 |
| 9.229 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Trumpets.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Trumpets.r.md` | - | 884 |
| 9.230 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Whip.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Whip.r.md` | - | 156 |
| 9.231 | `A.U.G\CtlPanel\SoundCDEV\Sounds\Whoosh.r` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\Sounds\Whoosh.r.md` | - | 725 |
| 9.232 | `A.U.G\CtlPanel\SoundCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\makefile.md` | - | 23 |
| 9.233 | `A.U.G\CtlPanel\SoundCDEV\sound.aii` | `docs/source/annotated/A.U.G\CtlPanel\SoundCDEV\sound.aii.md` | - | 3466 |
| 9.234 | `A.U.G\CtlPanel\TimeCDEV\Time.pii` | `docs/source/annotated/A.U.G\CtlPanel\TimeCDEV\Time.pii.md` | - | 1 |
| 9.235 | `A.U.G\CtlPanel\TimeCDEV\Time.r` | `docs/source/annotated/A.U.G\CtlPanel\TimeCDEV\Time.r.md` | - | 79 |
| 9.236 | `A.U.G\CtlPanel\TimeCDEV\TimeData.aii` | `docs/source/annotated/A.U.G\CtlPanel\TimeCDEV\TimeData.aii.md` | - | 342 |
| 9.237 | `A.U.G\CtlPanel\TimeCDEV\makefile` | `docs/source/annotated/A.U.G\CtlPanel\TimeCDEV\makefile.md` | - | 35 |
| 9.238 | `A.U.G\CtlPanel\TimeCDEV\td.ctl.tables` | `docs/source/annotated/A.U.G\CtlPanel\TimeCDEV\td.ctl.tables.md` | - | 420 |
| 9.239 | `A.U.G\CtlPanel\TimeCDEV\time.aii` | `docs/source/annotated/A.U.G\CtlPanel\TimeCDEV\time.aii.md` | - | 1579 |
| 9.240 | `A.U.G\CtlPanel\TimeCDEV\time.date.ctl` | `docs/source/annotated/A.U.G\CtlPanel\TimeCDEV\time.date.ctl.md` | - | 2734 |
| 9.241 | `A.U.G\CtlPanel\cdev.h` | `docs/source/annotated/A.U.G\CtlPanel\cdev.h.md` | - | 51 |
| 9.242 | `A.U.G\CtlPanel\commonmacros.h` | `docs/source/annotated/A.U.G\CtlPanel\commonmacros.h.md` | - | 133 |
| 9.243 | `A.U.G\CtlPanel\dp.h` | `docs/source/annotated/A.U.G\CtlPanel\dp.h.md` | - | 34 |
| 9.244 | `A.U.G\EasyAccess\EasyAccess.aii` | `docs/source/annotated/A.U.G\EasyAccess\EasyAccess.aii.md` | - | 2153 |
| 9.245 | `A.U.G\EasyAccess\EasyAccess.equ` | `docs/source/annotated/A.U.G\EasyAccess\EasyAccess.equ.md` | - | 149 |
| 9.246 | `A.U.G\EasyAccess\EasyAccess.make` | `docs/source/annotated/A.U.G\EasyAccess\EasyAccess.make.md` | - | 25 |
| 9.247 | `A.U.G\EasyAccess\ReleaseNotes` | `docs/source/annotated/A.U.G\EasyAccess\ReleaseNotes.md` | - | 15 |
| 9.248 | `A.U.G\Finder\About.aii` | `docs/source/annotated/A.U.G\Finder\About.aii.md` | - | 784 |
| 9.249 | `A.U.G\Finder\DP.equ` | `docs/source/annotated/A.U.G\Finder\DP.equ.md` | - | 112 |
| 9.250 | `A.U.G\Finder\Data.equ` | `docs/source/annotated/A.U.G\Finder\Data.equ.md` | - | 234 |
| 9.251 | `A.U.G\Finder\EasyMount\DES.aii` | `docs/source/annotated/A.U.G\Finder\EasyMount\DES.aii.md` | - | 993 |
| 9.252 | `A.U.G\Finder\EasyMount\EasyMount` | `docs/source/annotated/A.U.G\Finder\EasyMount\EasyMount.md` | - | 311 |
| 9.253 | `A.U.G\Finder\EasyMount\EasyMount.aii` | `docs/source/annotated/A.U.G\Finder\EasyMount\EasyMount.aii.md` | - | 3404 |
| 9.254 | `A.U.G\Finder\EasyMount\EasyMount.make` | `docs/source/annotated/A.U.G\Finder\EasyMount\EasyMount.make.md` | - | 20 |
| 9.255 | `A.U.G\Finder\EasyMount\EasyMount.rii` | `docs/source/annotated/A.U.G\Finder\EasyMount\EasyMount.rii.md` | - | 402 |
| 9.256 | `A.U.G\Finder\File.aii` | `docs/source/annotated/A.U.G\Finder\File.aii.md` | - | 8854 |
| 9.257 | `A.U.G\Finder\Finder` | `docs/source/annotated/A.U.G\Finder\Finder.md` | - | 1595 |
| 9.258 | `A.U.G\Finder\Finder.equ` | `docs/source/annotated/A.U.G\Finder\Finder.equ.md` | - | 721 |
| 9.259 | `A.U.G\Finder\Finder.make` | `docs/source/annotated/A.U.G\Finder\Finder.make.md` | - | 153 |
| 9.260 | `A.U.G\Finder\Finder.rez` | `docs/source/annotated/A.U.G\Finder\Finder.rez.md` | - | 26 |
| 9.261 | `A.U.G\Finder\Finder.rez.equ` | `docs/source/annotated/A.U.G\Finder\Finder.rez.equ.md` | - | 630 |
| 9.262 | `A.U.G\Finder\GSOS.aii` | `docs/source/annotated/A.U.G\Finder\GSOS.aii.md` | - | 4307 |
| 9.263 | `A.U.G\Finder\GSOS.equ` | `docs/source/annotated/A.U.G\Finder\GSOS.equ.md` | - | 474 |
| 9.264 | `A.U.G\Finder\GetInfo.aii` | `docs/source/annotated/A.U.G\Finder\GetInfo.aii.md` | - | 6548 |
| 9.265 | `A.U.G\Finder\GetInfo.equ` | `docs/source/annotated/A.U.G\Finder\GetInfo.equ.md` | - | 104 |
| 9.266 | `A.U.G\Finder\Help.aii` | `docs/source/annotated/A.U.G\Finder\Help.aii.md` | - | 227 |
| 9.267 | `A.U.G\Finder\IconObj.equ` | `docs/source/annotated/A.U.G\Finder\IconObj.equ.md` | - | 98 |
| 9.268 | `A.U.G\Finder\KeyboardNav\KeyboardNav.aii` | `docs/source/annotated/A.U.G\Finder\KeyboardNav\KeyboardNav.aii.md` | - | 2116 |
| 9.269 | `A.U.G\Finder\KeyboardNav\makefile` | `docs/source/annotated/A.U.G\Finder\KeyboardNav\makefile.md` | - | 23 |
| 9.270 | `A.U.G\Finder\Main.aii` | `docs/source/annotated/A.U.G\Finder\Main.aii.md` | - | 7841 |
| 9.271 | `A.U.G\Finder\Misc.aii` | `docs/source/annotated/A.U.G\Finder\Misc.aii.md` | - | 1927 |
| 9.272 | `A.U.G\Finder\MiscDialog.aii` | `docs/source/annotated/A.U.G\Finder\MiscDialog.aii.md` | - | 4832 |
| 9.273 | `A.U.G\Finder\Pascal.macros` | `docs/source/annotated/A.U.G\Finder\Pascal.macros.md` | - | 387 |
| 9.274 | `A.U.G\Finder\Release Notes.Finder` | `docs/source/annotated/A.U.G\Finder\Release Notes.Finder.md` | - | 39 |
| 9.275 | `A.U.G\Finder\Stack.aii` | `docs/source/annotated/A.U.G\Finder\Stack.aii.md` | - | 19 |
| 9.276 | `A.U.G\Finder\Strings.aii` | `docs/source/annotated/A.U.G\Finder\Strings.aii.md` | - | 679 |
| 9.277 | `A.U.G\Finder\Strings.equ` | `docs/source/annotated/A.U.G\Finder\Strings.equ.md` | - | 320 |
| 9.278 | `A.U.G\Finder\Utility.aii` | `docs/source/annotated/A.U.G\Finder\Utility.aii.md` | - | 2299 |
| 9.279 | `A.U.G\Finder\about.rez` | `docs/source/annotated/A.U.G\Finder\about.rez.md` | - | 256 |
| 9.280 | `A.U.G\Finder\alert.aii` | `docs/source/annotated/A.U.G\Finder\alert.aii.md` | - | 1764 |
| 9.281 | `A.U.G\Finder\all.macros` | `docs/source/annotated/A.U.G\Finder\all.macros.md` | - | 8837 |
| 9.282 | `A.U.G\Finder\buffers.aii` | `docs/source/annotated/A.U.G\Finder\buffers.aii.md` | - | 308 |
| 9.283 | `A.U.G\Finder\common.aii` | `docs/source/annotated/A.U.G\Finder\common.aii.md` | - | 1973 |
| 9.284 | `A.U.G\Finder\data.aii` | `docs/source/annotated/A.U.G\Finder\data.aii.md` | - | 551 |
| 9.285 | `A.U.G\Finder\dialog.rez` | `docs/source/annotated/A.U.G\Finder\dialog.rez.md` | - | 1407 |
| 9.286 | `A.U.G\Finder\drives.aii` | `docs/source/annotated/A.U.G\Finder\drives.aii.md` | - | 4079 |
| 9.287 | `A.U.G\Finder\fififione.aii` | `docs/source/annotated/A.U.G\Finder\fififione.aii.md` | - | 705 |
| 9.288 | `A.U.G\Finder\fififitwo.aii` | `docs/source/annotated/A.U.G\Finder\fififitwo.aii.md` | - | 493 |
| 9.289 | `A.U.G\Finder\help.rez` | `docs/source/annotated/A.U.G\Finder\help.rez.md` | - | 413 |
| 9.290 | `A.U.G\Finder\icons.aii` | `docs/source/annotated/A.U.G\Finder\icons.aii.md` | - | 5592 |
| 9.291 | `A.U.G\Finder\icons.rez` | `docs/source/annotated/A.U.G\Finder\icons.rez.md` | - | 4142 |
| 9.292 | `A.U.G\Finder\icons2.aii` | `docs/source/annotated/A.U.G\Finder\icons2.aii.md` | - | 7385 |
| 9.293 | `A.U.G\Finder\main.rez` | `docs/source/annotated/A.U.G\Finder\main.rez.md` | - | 864 |
| 9.294 | `A.U.G\Finder\map` | `docs/source/annotated/A.U.G\Finder\map.md` | - | 1749 |
| 9.295 | `A.U.G\Finder\match.aii` | `docs/source/annotated/A.U.G\Finder\match.aii.md` | - | 5853 |
| 9.296 | `A.U.G\Finder\match.equ` | `docs/source/annotated/A.U.G\Finder\match.equ.md` | - | 24 |
| 9.297 | `A.U.G\Finder\matchIIGS.r` | `docs/source/annotated/A.U.G\Finder\matchIIGS.r.md` | - | 278 |
| 9.298 | `A.U.G\Finder\menu.aii` | `docs/source/annotated/A.U.G\Finder\menu.aii.md` | - | 6169 |
| 9.299 | `A.U.G\Finder\prefs.rez` | `docs/source/annotated/A.U.G\Finder\prefs.rez.md` | - | 340 |
| 9.300 | `A.U.G\Finder\request.aii` | `docs/source/annotated/A.U.G\Finder\request.aii.md` | - | 3241 |
| 9.301 | `A.U.G\Finder\resource.equ` | `docs/source/annotated/A.U.G\Finder\resource.equ.md` | - | 93 |
| 9.302 | `A.U.G\Finder\shutdown.rez` | `docs/source/annotated/A.U.G\Finder\shutdown.rez.md` | - | 170 |
| 9.303 | `A.U.G\Finder\special.macros` | `docs/source/annotated/A.U.G\Finder\special.macros.md` | - | 92 |
| 9.304 | `A.U.G\Finder\util.aii` | `docs/source/annotated/A.U.G\Finder\util.aii.md` | - | 6821 |
| 9.305 | `A.U.G\Finder\verify.aii` | `docs/source/annotated/A.U.G\Finder\verify.aii.md` | - | 2319 |
| 9.306 | `A.U.G\Finder\windowBlk.equ` | `docs/source/annotated/A.U.G\Finder\windowBlk.equ.md` | - | 25 |
| 9.307 | `A.U.G\GSCalcNDA\BuildEverything` | `docs/source/annotated/A.U.G\GSCalcNDA\BuildEverything.md` | - | 35 |
| 9.308 | `A.U.G\GSCalcNDA\GSCalcNDA.pii` | `docs/source/annotated/A.U.G\GSCalcNDA\GSCalcNDA.pii.md` | - | 1316 |
| 9.309 | `A.U.G\GSCalcNDA\NDAHeader.aii` | `docs/source/annotated/A.U.G\GSCalcNDA\NDAHeader.aii.md` | - | 120 |
| 9.310 | `A.U.G\GSCalcNDA\Release Notes.GSCalcNDA` | `docs/source/annotated/A.U.G\GSCalcNDA\Release Notes.GSCalcNDA.md` | - | 11 |
| 9.311 | `A.U.G\GSCalcNDA\makefile` | `docs/source/annotated/A.U.G\GSCalcNDA\makefile.md` | - | 35 |
| 9.312 | `A.U.G\InstallerScripts\ADV.DISK.UTIL` | `docs/source/annotated/A.U.G\InstallerScripts\ADV.DISK.UTIL.md` | - | 18 |
| 9.313 | `A.U.G\InstallerScripts\APPLE.MIDI` | `docs/source/annotated/A.U.G\InstallerScripts\APPLE.MIDI.md` | - | 25 |
| 9.314 | `A.U.G\InstallerScripts\APPLEDISK5.25` | `docs/source/annotated/A.U.G\InstallerScripts\APPLEDISK5.25.md` | - | 18 |
| 9.315 | `A.U.G\InstallerScripts\APPLESHARE` | `docs/source/annotated/A.U.G\InstallerScripts\APPLESHARE.md` | - | 137 |
| 9.316 | `A.U.G\InstallerScripts\ATIMAGEWRITER` | `docs/source/annotated/A.U.G\InstallerScripts\ATIMAGEWRITER.md` | - | 123 |
| 9.317 | `A.U.G\InstallerScripts\ATIMAGEWRITERLQ` | `docs/source/annotated/A.U.G\InstallerScripts\ATIMAGEWRITERLQ.md` | - | 123 |
| 9.318 | `A.U.G\InstallerScripts\All.Drivers` | `docs/source/annotated/A.U.G\InstallerScripts\All.Drivers.md` | - | 60 |
| 9.319 | `A.U.G\InstallerScripts\Animation.Tool` | `docs/source/annotated/A.U.G\InstallerScripts\Animation.Tool.md` | - | 18 |
| 9.320 | `A.U.G\InstallerScripts\Apple.Bowl` | `docs/source/annotated/A.U.G\InstallerScripts\Apple.Bowl.md` | - | 18 |
| 9.321 | `A.U.G\InstallerScripts\AppleShare3.5` | `docs/source/annotated/A.U.G\InstallerScripts\AppleShare3.5.md` | - | 887 |
| 9.322 | `A.U.G\InstallerScripts\ArchiverGS` | `docs/source/annotated/A.U.G\InstallerScripts\ArchiverGS.md` | - | 18 |
| 9.323 | `A.U.G\InstallerScripts\Aristotle.Patch` | `docs/source/annotated/A.U.G\InstallerScripts\Aristotle.Patch.md` | - | 18 |
| 9.324 | `A.U.G\InstallerScripts\CARD6850.MIDI` | `docs/source/annotated/A.U.G\InstallerScripts\CARD6850.MIDI.md` | - | 25 |
| 9.325 | `A.U.G\InstallerScripts\CD.Driver` | `docs/source/annotated/A.U.G\InstallerScripts\CD.Driver.md` | - | 53 |
| 9.326 | `A.U.G\InstallerScripts\CDROM` | `docs/source/annotated/A.U.G\InstallerScripts\CDROM.md` | - | 46 |
| 9.327 | `A.U.G\InstallerScripts\CloseView.Init` | `docs/source/annotated/A.U.G\InstallerScripts\CloseView.Init.md` | - | 20 |
| 9.328 | `A.U.G\InstallerScripts\DCIMAGEWRITER` | `docs/source/annotated/A.U.G\InstallerScripts\DCIMAGEWRITER.md` | - | 39 |
| 9.329 | `A.U.G\InstallerScripts\DCIMAGEWRITERLQ` | `docs/source/annotated/A.U.G\InstallerScripts\DCIMAGEWRITERLQ.md` | - | 39 |
| 9.330 | `A.U.G\InstallerScripts\DOS3.3.FST` | `docs/source/annotated/A.U.G\InstallerScripts\DOS3.3.FST.md` | - | 18 |
| 9.331 | `A.U.G\InstallerScripts\EPSON` | `docs/source/annotated/A.U.G\InstallerScripts\EPSON.md` | - | 46 |
| 9.332 | `A.U.G\InstallerScripts\Easy.Access` | `docs/source/annotated/A.U.G\InstallerScripts\Easy.Access.md` | - | 20 |
| 9.333 | `A.U.G\InstallerScripts\EtherTalk` | `docs/source/annotated/A.U.G\InstallerScripts\EtherTalk.md` | - | 74 |
| 9.334 | `A.U.G\InstallerScripts\FONTS` | `docs/source/annotated/A.U.G\InstallerScripts\FONTS.md` | - | 81 |
| 9.335 | `A.U.G\InstallerScripts\Find.File.NDA` | `docs/source/annotated/A.U.G\InstallerScripts\Find.File.NDA.md` | - | 18 |
| 9.336 | `A.U.G\InstallerScripts\Fonts.Max` | `docs/source/annotated/A.U.G\InstallerScripts\Fonts.Max.md` | - | 397 |
| 9.337 | `A.U.G\InstallerScripts\Fonts.Std` | `docs/source/annotated/A.U.G\InstallerScripts\Fonts.Std.md` | - | 235 |
| 9.338 | `A.U.G\InstallerScripts\GSCalc.NDA` | `docs/source/annotated/A.U.G\InstallerScripts\GSCalc.NDA.md` | - | 18 |
| 9.339 | `A.U.G\InstallerScripts\HD.Driver` | `docs/source/annotated/A.U.G\InstallerScripts\HD.Driver.md` | - | 46 |
| 9.340 | `A.U.G\InstallerScripts\HFS.FST` | `docs/source/annotated/A.U.G\InstallerScripts\HFS.FST.md` | - | 18 |
| 9.341 | `A.U.G\InstallerScripts\INST.SYS.MIN` | `docs/source/annotated/A.U.G\InstallerScripts\INST.SYS.MIN.md` | - | 708 |
| 9.342 | `A.U.G\InstallerScripts\INST.SYSF.NOFIN` | `docs/source/annotated/A.U.G\InstallerScripts\INST.SYSF.NOFIN.md` | - | 981 |
| 9.343 | `A.U.G\InstallerScripts\INSTAL.SYS.FILE` | `docs/source/annotated/A.U.G\InstallerScripts\INSTAL.SYS.FILE.md` | - | 1077 |
| 9.344 | `A.U.G\InstallerScripts\LASERWRITER` | `docs/source/annotated/A.U.G\InstallerScripts\LASERWRITER.md` | - | 158 |
| 9.345 | `A.U.G\InstallerScripts\Local.Net.Boot` | `docs/source/annotated/A.U.G\InstallerScripts\Local.Net.Boot.md` | - | 867 |
| 9.346 | `A.U.G\InstallerScripts\MEDIACTRL` | `docs/source/annotated/A.U.G\InstallerScripts\MEDIACTRL.md` | - | 74 |
| 9.347 | `A.U.G\InstallerScripts\MSDOS.FST` | `docs/source/annotated/A.U.G\InstallerScripts\MSDOS.FST.md` | - | 20 |
| 9.348 | `A.U.G\InstallerScripts\MediaCtrl.CDSC` | `docs/source/annotated/A.U.G\InstallerScripts\MediaCtrl.CDSC.md` | - | 60 |
| 9.349 | `A.U.G\InstallerScripts\MediaCtrl.P2000` | `docs/source/annotated/A.U.G\InstallerScripts\MediaCtrl.P2000.md` | - | 39 |
| 9.350 | `A.U.G\InstallerScripts\MediaCtrl.P4200` | `docs/source/annotated/A.U.G\InstallerScripts\MediaCtrl.P4200.md` | - | 39 |
| 9.351 | `A.U.G\InstallerScripts\NAMER` | `docs/source/annotated/A.U.G\InstallerScripts\NAMER.md` | - | 40 |
| 9.352 | `A.U.G\InstallerScripts\Pascal.FST` | `docs/source/annotated/A.U.G\InstallerScripts\Pascal.FST.md` | - | 18 |
| 9.353 | `A.U.G\InstallerScripts\Quick.Logoff` | `docs/source/annotated/A.U.G\InstallerScripts\Quick.Logoff.md` | - | 18 |
| 9.354 | `A.U.G\InstallerScripts\QuickerGraph` | `docs/source/annotated/A.U.G\InstallerScripts\QuickerGraph.md` | - | 18 |
| 9.355 | `A.U.G\InstallerScripts\RAM5` | `docs/source/annotated/A.U.G\InstallerScripts\RAM5.md` | - | 18 |
| 9.356 | `A.U.G\InstallerScripts\SCSI.HARD.DISK` | `docs/source/annotated/A.U.G\InstallerScripts\SCSI.HARD.DISK.md` | - | 34 |
| 9.357 | `A.U.G\InstallerScripts\Scan6.0` | `docs/source/annotated/A.U.G\InstallerScripts\Scan6.0.md` | - | 33 |
| 9.358 | `A.U.G\InstallerScripts\Scanner.Driver` | `docs/source/annotated/A.U.G\InstallerScripts\Scanner.Driver.md` | - | 46 |
| 9.359 | `A.U.G\InstallerScripts\Server.Sys.File` | `docs/source/annotated/A.U.G\InstallerScripts\Server.Sys.File.md` | - | 884 |
| 9.360 | `A.U.G\InstallerScripts\Slinky` | `docs/source/annotated/A.U.G\InstallerScripts\Slinky.md` | - | 18 |
| 9.361 | `A.U.G\InstallerScripts\Sounds.All` | `docs/source/annotated/A.U.G\InstallerScripts\Sounds.All.md` | - | 102 |
| 9.362 | `A.U.G\InstallerScripts\Tape.Driver` | `docs/source/annotated/A.U.G\InstallerScripts\Tape.Driver.md` | - | 46 |
| 9.363 | `A.U.G\InstallerScripts\Tape6.0` | `docs/source/annotated/A.U.G\InstallerScripts\Tape6.0.md` | - | 32 |
| 9.364 | `A.U.G\InstallerScripts\TeachGS` | `docs/source/annotated/A.U.G\InstallerScripts\TeachGS.md` | - | 39 |
| 9.365 | `A.U.G\InstallerScripts\UNIDISK3.5` | `docs/source/annotated/A.U.G\InstallerScripts\UNIDISK3.5.md` | - | 18 |
| 9.366 | `A.U.G\InstallerScripts\VIDEOMIX` | `docs/source/annotated/A.U.G\InstallerScripts\VIDEOMIX.md` | - | 39 |
| 9.367 | `A.U.G\InstallerScripts\VideoKeyboard` | `docs/source/annotated/A.U.G\InstallerScripts\VideoKeyboard.md` | - | 20 |
| 9.368 | `A.U.G\InstallerScripts\stuff` | `docs/source/annotated/A.U.G\InstallerScripts\stuff.md` | - | 1 |
| 9.369 | `A.U.G\InstallerScripts\stylewriter` | `docs/source/annotated/A.U.G\InstallerScripts\stylewriter.md` | - | 39 |
| 9.370 | `A.U.G\InstallerScripts\synthLAB` | `docs/source/annotated/A.U.G\InstallerScripts\synthLAB.md` | - | 158 |
| 9.371 | `A.U.G\Installer\Data.asm` | `docs/source/annotated/A.U.G\Installer\Data.asm.md` | - | 2371 |
| 9.372 | `A.U.G\Installer\GString.lib` | `docs/source/annotated/A.U.G\Installer\GString.lib.md` | - | 4615 |
| 9.373 | `A.U.G\Installer\Install.asm` | `docs/source/annotated/A.U.G\Installer\Install.asm.md` | - | 8743 |
| 9.374 | `A.U.G\Installer\Installer` | `docs/source/annotated/A.U.G\Installer\Installer.md` | - | 533 |
| 9.375 | `A.U.G\Installer\Installer.Dev` | `docs/source/annotated/A.U.G\Installer\Installer.Dev.md` | - | 544 |
| 9.376 | `A.U.G\Installer\Installer.Equates` | `docs/source/annotated/A.U.G\Installer\Installer.Equates.md` | - | 633 |
| 9.377 | `A.U.G\Installer\Installer.I` | `docs/source/annotated/A.U.G\Installer\Installer.I.md` | - | 124 |
| 9.378 | `A.U.G\Installer\Installer.Records` | `docs/source/annotated/A.U.G\Installer\Installer.Records.md` | - | 82 |
| 9.379 | `A.U.G\Installer\Installer.r` | `docs/source/annotated/A.U.G\Installer\Installer.r.md` | - | 2174 |
| 9.380 | `A.U.G\Installer\Main.asm` | `docs/source/annotated/A.U.G\Installer\Main.asm.md` | - | 3999 |
| 9.381 | `A.U.G\Installer\MainSub.asm` | `docs/source/annotated/A.U.G\Installer\MainSub.asm.md` | - | 5751 |
| 9.382 | `A.U.G\Installer\MakeFile` | `docs/source/annotated/A.U.G\Installer\MakeFile.md` | - | 82 |
| 9.383 | `A.U.G\Installer\Objects\GSOString.lib` | `docs/source/annotated/A.U.G\Installer\Objects\GSOString.lib.md` | - | 194 |
| 9.384 | `A.U.G\Installer\Objects\Installer.Load` | `docs/source/annotated/A.U.G\Installer\Objects\Installer.Load.md` | - | 544 |
| 9.385 | `A.U.G\Installer\Objects\Installer.Res.d` | `docs/source/annotated/A.U.G\Installer\Objects\Installer.Res.d.md` | - | 0 |
| 9.386 | `A.U.G\Installer\Release Notes.Installer` | `docs/source/annotated/A.U.G\Installer\Release Notes.Installer.md` | - | 1975 |
| 9.387 | `A.U.G\Installer\Startup.asm` | `docs/source/annotated/A.U.G\Installer\Startup.asm.md` | - | 1387 |
| 9.388 | `A.U.G\Installer\Subroutines.asm` | `docs/source/annotated/A.U.G\Installer\Subroutines.asm.md` | - | 3240 |
| 9.389 | `A.U.G\Installer\Version.Macros` | `docs/source/annotated/A.U.G\Installer\Version.Macros.md` | - | 31 |
| 9.390 | `A.U.G\MediaCtl\AppleCDSC\AppleCDSC.aii` | `docs/source/annotated/A.U.G\MediaCtl\AppleCDSC\AppleCDSC.aii.md` | - | 4112 |
| 9.391 | `A.U.G\MediaCtl\AppleCDSC\AppleCDSC.make` | `docs/source/annotated/A.U.G\MediaCtl\AppleCDSC\AppleCDSC.make.md` | - | 12 |
| 9.392 | `A.U.G\MediaCtl\BuildEverthing` | `docs/source/annotated/A.U.G\MediaCtl\BuildEverthing.md` | - | 44 |
| 9.393 | `A.U.G\MediaCtl\MediaCtlCDev\MediaCtrl.aii` | `docs/source/annotated/A.U.G\MediaCtl\MediaCtlCDev\MediaCtrl.aii.md` | - | 2551 |
| 9.394 | `A.U.G\MediaCtl\MediaCtlCDev\MediaCtrl.make` | `docs/source/annotated/A.U.G\MediaCtl\MediaCtlCDev\MediaCtrl.make.md` | - | 18 |
| 9.395 | `A.U.G\MediaCtl\MediaCtlCDev\MediaCtrl.r` | `docs/source/annotated/A.U.G\MediaCtl\MediaCtlCDev\MediaCtrl.r.md` | - | 110 |
| 9.396 | `A.U.G\MediaCtl\MediaCtlNDA\MediaCtlNDA.make` | `docs/source/annotated/A.U.G\MediaCtl\MediaCtlNDA\MediaCtlNDA.make.md` | - | 25 |
| 9.397 | `A.U.G\MediaCtl\MediaCtlNDA\MediaCtlNDA.pii` | `docs/source/annotated/A.U.G\MediaCtl\MediaCtlNDA\MediaCtlNDA.pii.md` | - | 908 |
| 9.398 | `A.U.G\MediaCtl\MediaCtlNDA\MediaCtlNDA.rii` | `docs/source/annotated/A.U.G\MediaCtl\MediaCtlNDA\MediaCtlNDA.rii.md` | - | 32 |
| 9.399 | `A.U.G\MediaCtl\MediaCtlNDA\MediaCtlUNIT.pii` | `docs/source/annotated/A.U.G\MediaCtl\MediaCtlNDA\MediaCtlUNIT.pii.md` | - | 1133 |
| 9.400 | `A.U.G\MediaCtl\P4200\P4200.aii` | `docs/source/annotated/A.U.G\MediaCtl\P4200\P4200.aii.md` | - | 3662 |
| 9.401 | `A.U.G\MediaCtl\P4200\P4200.make` | `docs/source/annotated/A.U.G\MediaCtl\P4200\P4200.make.md` | - | 21 |
| 9.402 | `A.U.G\MediaCtl\P4200\P4200.r` | `docs/source/annotated/A.U.G\MediaCtl\P4200\P4200.r.md` | - | 22 |
| 9.403 | `A.U.G\MediaCtl\P4200\P4200Unit.pii` | `docs/source/annotated/A.U.G\MediaCtl\P4200\P4200Unit.pii.md` | - | 52 |
| 9.404 | `A.U.G\MediaCtl\Pioneer2000\P2000.aii` | `docs/source/annotated/A.U.G\MediaCtl\Pioneer2000\P2000.aii.md` | - | 2848 |
| 9.405 | `A.U.G\MediaCtl\Pioneer2000\P2000.make` | `docs/source/annotated/A.U.G\MediaCtl\Pioneer2000\P2000.make.md` | - | 12 |
| 9.406 | `A.U.G\MediaCtl\Release Notes.MediaCtl` | `docs/source/annotated/A.U.G\MediaCtl\Release Notes.MediaCtl.md` | - | 32 |
| 9.407 | `A.U.G\VideoKeyboard\Key.a` | `docs/source/annotated/A.U.G\VideoKeyboard\Key.a.md` | - | 2005 |
| 9.408 | `A.U.G\VideoKeyboard\Key.equ` | `docs/source/annotated/A.U.G\VideoKeyboard\Key.equ.md` | - | 355 |
| 9.409 | `A.U.G\VideoKeyboard\KeyData.a` | `docs/source/annotated/A.U.G\VideoKeyboard\KeyData.a.md` | - | 794 |
| 9.410 | `A.U.G\VideoKeyboard\Main.a` | `docs/source/annotated/A.U.G\VideoKeyboard\Main.a.md` | - | 715 |
| 9.411 | `A.U.G\VideoKeyboard\MakeFile` | `docs/source/annotated/A.U.G\VideoKeyboard\MakeFile.md` | - | 35 |
| 9.412 | `A.U.G\VideoKeyboard\Mouse.a` | `docs/source/annotated/A.U.G\VideoKeyboard\Mouse.a.md` | - | 846 |
| 9.413 | `A.U.G\VideoKeyboard\ReleaseNotes` | `docs/source/annotated/A.U.G\VideoKeyboard\ReleaseNotes.md` | - | 20 |
| 9.414 | `A.U.G\VideoKeyboard\Window.a` | `docs/source/annotated/A.U.G\VideoKeyboard\Window.a.md` | - | 3051 |
| 9.415 | `A.U.G\VideoMix\VideoMix.INIT\makefile` | `docs/source/annotated/A.U.G\VideoMix\VideoMix.INIT\makefile.md` | - | 11 |
| 9.416 | `A.U.G\VideoMix\VideoMix.INIT\vdinit.asm` | `docs/source/annotated/A.U.G\VideoMix\VideoMix.INIT\vdinit.asm.md` | - | 111 |
| 9.417 | `A.U.G\VideoMix\VideoMix.NDA\PokeyNDA.Pii` | `docs/source/annotated/A.U.G\VideoMix\VideoMix.NDA\PokeyNDA.Pii.md` | - | 1439 |
| 9.418 | `A.U.G\VideoMix\VideoMix.NDA\PokeyUnit.Pii` | `docs/source/annotated/A.U.G\VideoMix\VideoMix.NDA\PokeyUnit.Pii.md` | - | 723 |
| 9.419 | `A.U.G\VideoMix\VideoMix.NDA\VideoMixNDA.rii` | `docs/source/annotated/A.U.G\VideoMix\VideoMix.NDA\VideoMixNDA.rii.md` | - | 32 |
| 9.420 | `A.U.G\VideoMix\VideoMix.NDA\makefile` | `docs/source/annotated/A.U.G\VideoMix\VideoMix.NDA\makefile.md` | - | 32 |
## Phase 10: Miscellaneous

**Files:** 127 | **Lines:** 138,394

| # | Original Source | Annotation Location | Bank | Lines |
|---|-----------------|---------------------|------|-------|
| 10.01 | `BASIC.SYSTEM\BASIC.SYSTEM` | `docs/source/annotated/BASIC.SYSTEM\BASIC.SYSTEM.md` | - | 126 |
| 10.02 | `BASIC.SYSTEM\BLaunch.aii` | `docs/source/annotated/BASIC.SYSTEM\BLaunch.aii.md` | - | 665 |
| 10.03 | `BASIC.SYSTEM\BLaunch.macros` | `docs/source/annotated/BASIC.SYSTEM\BLaunch.macros.md` | - | 226 |
| 10.04 | `BASIC.SYSTEM\EQUATES` | `docs/source/annotated/BASIC.SYSTEM\EQUATES.md` | - | 195 |
| 10.05 | `BASIC.SYSTEM\GLOBALS` | `docs/source/annotated/BASIC.SYSTEM\GLOBALS.md` | - | 341 |
| 10.06 | `BASIC.SYSTEM\LOADER` | `docs/source/annotated/BASIC.SYSTEM\LOADER.md` | - | 383 |
| 10.07 | `BASIC.SYSTEM\MAIN` | `docs/source/annotated/BASIC.SYSTEM\MAIN.md` | - | 4828 |
| 10.08 | `BASIC.SYSTEM\Makefile` | `docs/source/annotated/BASIC.SYSTEM\Makefile.md` | - | 53 |
| 10.09 | `Debugger\Debug.Init.makeout` | `docs/source/annotated/Debugger\Debug.Init.makeout.md` | - | 9 |
| 10.10 | `Debugger\Debug.aii.makeout` | `docs/source/annotated/Debugger\Debug.aii.makeout.md` | - | 1 |
| 10.11 | `Debugger\GSBug.Templates` | `docs/source/annotated/Debugger\GSBug.Templates.md` | - | 2474 |
| 10.12 | `Debugger\Notes for SCM builds` | `docs/source/annotated/Debugger\Notes for SCM builds.md` | - | 118 |
| 10.13 | `Debugger\Old.Debugger.Comments.1988` | `docs/source/annotated/Debugger\Old.Debugger.Comments.1988.md` | - | 690 |
| 10.14 | `Debugger\debug.aii` | `docs/source/annotated/Debugger\debug.aii.md` | - | 19278 |
| 10.15 | `Debugger\debug.init` | `docs/source/annotated/Debugger\debug.init.md` | - | 414 |
| 10.16 | `Debugger\debug.make` | `docs/source/annotated/Debugger\debug.make.md` | - | 16 |
| 10.17 | `Debugger\debug.rom.make` | `docs/source/annotated/Debugger\debug.rom.make.md` | - | 18 |
| 10.18 | `Debugger\dosnames.aii` | `docs/source/annotated/Debugger\dosnames.aii.md` | - | 575 |
| 10.19 | `Debugger\dsect.macros` | `docs/source/annotated/Debugger\dsect.macros.md` | - | 143 |
| 10.20 | `Debugger\equates.i` | `docs/source/annotated/Debugger\equates.i.md` | - | 157 |
| 10.21 | `Debugger\history.aii` | `docs/source/annotated/Debugger\history.aii.md` | - | 977 |
| 10.22 | `Debugger\makefile` | `docs/source/annotated/Debugger\makefile.md` | - | 38 |
| 10.23 | `Debugger\misc.aii` | `docs/source/annotated/Debugger\misc.aii.md` | - | 225 |
| 10.24 | `Debugger\requestnames.aii` | `docs/source/annotated/Debugger\requestnames.aii.md` | - | 593 |
| 10.25 | `Debugger\saverest.macros` | `docs/source/annotated/Debugger\saverest.macros.md` | - | 183 |
| 10.26 | `Debugger\templateTest` | `docs/source/annotated/Debugger\templateTest.md` | - | 5 |
| 10.27 | `Debugger\to do` | `docs/source/annotated/Debugger\to do.md` | - | 66 |
| 10.28 | `Debugger\toolnames.aii` | `docs/source/annotated/Debugger\toolnames.aii.md` | - | 3606 |
| 10.29 | `GSInfo\GS Analyzer Triggers` | `docs/source/annotated/GSInfo\GS Analyzer Triggers.md` | - | 54 |
| 10.30 | `GSInfo\GS Battery RAM` | `docs/source/annotated/GSInfo\GS Battery RAM.md` | - | 87 |
| 10.31 | `GSInfo\GS Memory Map` | `docs/source/annotated/GSInfo\GS Memory Map.md` | - | 1411 |
| 10.32 | `GSInfo\GS Message Type List` | `docs/source/annotated/GSInfo\GS Message Type List.md` | - | 40 |
| 10.33 | `GSInfo\GS Request Codes` | `docs/source/annotated/GSInfo\GS Request Codes.md` | - | 73 |
| 10.34 | `GSInfo\GS Resource Types` | `docs/source/annotated/GSInfo\GS Resource Types.md` | - | 84 |
| 10.35 | `GSInfo\GS Scrap Types` | `docs/source/annotated/GSInfo\GS Scrap Types.md` | - | 39 |
| 10.36 | `GSInfo\GS Supervisory Driver IDs` | `docs/source/annotated/GSInfo\GS Supervisory Driver IDs.md` | - | 33 |
| 10.37 | `GSInfo\GS SysBeep2 Codes` | `docs/source/annotated/GSInfo\GS SysBeep2 Codes.md` | - | 105 |
| 10.38 | `IIGS source code (1983).daa` | `docs/source/annotated/IIGS source code (1983).daa.md` | - | 68284 |
| 10.39 | `MountImageGS\MountImage.aii` | `docs/source/annotated/MountImageGS\MountImage.aii.md` | - | 1871 |
| 10.40 | `MountImageGS\MountImage.r` | `docs/source/annotated/MountImageGS\MountImage.r.md` | - | 149 |
| 10.41 | `MountImageGS\MountImageGS` | `docs/source/annotated/MountImageGS\MountImageGS.md` | - | 79 |
| 10.42 | `MountImageGS\MountImageGS.make` | `docs/source/annotated/MountImageGS\MountImageGS.make.md` | - | 32 |
| 10.43 | `MountImageGS\MountImageGS.makeout` | `docs/source/annotated/MountImageGS\MountImageGS.makeout.md` | - | 7 |
| 10.44 | `NuMustang\CalcSubrs.aii` | `docs/source/annotated/NuMustang\CalcSubrs.aii.md` | - | 765 |
| 10.45 | `NuMustang\DrivSubrs.aii` | `docs/source/annotated/NuMustang\DrivSubrs.aii.md` | - | 1056 |
| 10.46 | `NuMustang\Equates.aii` | `docs/source/annotated/NuMustang\Equates.aii.md` | - | 598 |
| 10.47 | `NuMustang\Format.aii` | `docs/source/annotated/NuMustang\Format.aii.md` | - | 1430 |
| 10.48 | `NuMustang\Host.aii` | `docs/source/annotated/NuMustang\Host.aii.md` | - | 1569 |
| 10.49 | `NuMustang\NuMustang.aii` | `docs/source/annotated/NuMustang\NuMustang.aii.md` | - | 114 |
| 10.50 | `NuMustang\NuMustang.make` | `docs/source/annotated/NuMustang\NuMustang.make.md` | - | 33 |
| 10.51 | `NuMustang\ReadWriteBoot.aii` | `docs/source/annotated/NuMustang\ReadWriteBoot.aii.md` | - | 926 |
| 10.52 | `NuMustang\ReadWriteData.aii` | `docs/source/annotated/NuMustang\ReadWriteData.aii.md` | - | 1037 |
| 10.53 | `NuMustang\Reset.Init.Idle.aii` | `docs/source/annotated/NuMustang\Reset.Init.Idle.aii.md` | - | 731 |
| 10.54 | `NuMustang\SelfTest.aii` | `docs/source/annotated/NuMustang\SelfTest.aii.md` | - | 2714 |
| 10.55 | `NuMustang\SmartBuss.aii` | `docs/source/annotated/NuMustang\SmartBuss.aii.md` | - | 878 |
| 10.56 | `NuMustang\StatusControl.aii` | `docs/source/annotated/NuMustang\StatusControl.aii.md` | - | 517 |
| 10.57 | `NuMustang\ZPageInit.aii` | `docs/source/annotated/NuMustang\ZPageInit.aii.md` | - | 201 |
| 10.58 | `NuMustang\checksum.c` | `docs/source/annotated/NuMustang\checksum.c.md` | - | 194 |
| 10.59 | `NuMustang\checksum.make` | `docs/source/annotated/NuMustang\checksum.make.md` | - | 24 |
| 10.60 | `SD.ODDS.N.Ends\A.U.G.ToDiskImage` | `docs/source/annotated/SD.ODDS.N.Ends\A.U.G.ToDiskImage.md` | - | 201 |
| 10.61 | `SD.ODDS.N.Ends\APW.Scripts\Build.Fonts` | `docs/source/annotated/SD.ODDS.N.Ends\APW.Scripts\Build.Fonts.md` | - | 39 |
| 10.62 | `SD.ODDS.N.Ends\APW.Scripts\Build.Install` | `docs/source/annotated/SD.ODDS.N.Ends\APW.Scripts\Build.Install.md` | - | 106 |
| 10.63 | `SD.ODDS.N.Ends\APW.Scripts\Build.Synth` | `docs/source/annotated/SD.ODDS.N.Ends\APW.Scripts\Build.Synth.md` | - | 30 |
| 10.64 | `SD.ODDS.N.Ends\APW.Scripts\Build.SysDisk` | `docs/source/annotated/SD.ODDS.N.Ends\APW.Scripts\Build.SysDisk.md` | - | 66 |
| 10.65 | `SD.ODDS.N.Ends\APW.Scripts\Build.SysTools1` | `docs/source/annotated/SD.ODDS.N.Ends\APW.Scripts\Build.SysTools1.md` | - | 83 |
| 10.66 | `SD.ODDS.N.Ends\APW.Scripts\Build.SysTools2` | `docs/source/annotated/SD.ODDS.N.Ends\APW.Scripts\Build.SysTools2.md` | - | 67 |
| 10.67 | `SD.ODDS.N.Ends\APW.Scripts\Init6.0` | `docs/source/annotated/SD.ODDS.N.Ends\APW.Scripts\Init6.0.md` | - | 13 |
| 10.68 | `SD.ODDS.N.Ends\All.Macros.Make` | `docs/source/annotated/SD.ODDS.N.Ends\All.Macros.Make.md` | - | 45 |
| 10.69 | `SD.ODDS.N.Ends\BuildAll` | `docs/source/annotated/SD.ODDS.N.Ends\BuildAll.md` | - | 94 |
| 10.70 | `SD.ODDS.N.Ends\BuildLatest` | `docs/source/annotated/SD.ODDS.N.Ends\BuildLatest.md` | - | 72 |
| 10.71 | `SD.ODDS.N.Ends\CLOCK.PATCH` | `docs/source/annotated/SD.ODDS.N.Ends\CLOCK.PATCH.md` | - | 35 |
| 10.72 | `SD.ODDS.N.Ends\CheckOutAll` | `docs/source/annotated/SD.ODDS.N.Ends\CheckOutAll.md` | - | 20 |
| 10.73 | `SD.ODDS.N.Ends\CopyAll` | `docs/source/annotated/SD.ODDS.N.Ends\CopyAll.md` | - | 76 |
| 10.74 | `SD.ODDS.N.Ends\FType.Apple` | `docs/source/annotated/SD.ODDS.N.Ends\FType.Apple.md` | - | 32 |
| 10.75 | `SD.ODDS.N.Ends\Finder.Icons` | `docs/source/annotated/SD.ODDS.N.Ends\Finder.Icons.md` | - | 22 |
| 10.76 | `SD.ODDS.N.Ends\FoldersOnDiskImage` | `docs/source/annotated/SD.ODDS.N.Ends\FoldersOnDiskImage.md` | - | 105 |
| 10.77 | `SD.ODDS.N.Ends\FontsToDiskImage` | `docs/source/annotated/SD.ODDS.N.Ends\FontsToDiskImage.md` | - | 137 |
| 10.78 | `SD.ODDS.N.Ends\GSOSToDiskImage` | `docs/source/annotated/SD.ODDS.N.Ends\GSOSToDiskImage.md` | - | 113 |
| 10.79 | `SD.ODDS.N.Ends\Mount6.0Projects` | `docs/source/annotated/SD.ODDS.N.Ends\Mount6.0Projects.md` | - | 72 |
| 10.80 | `SD.ODDS.N.Ends\MountAll` | `docs/source/annotated/SD.ODDS.N.Ends\MountAll.md` | - | 69 |
| 10.81 | `SD.ODDS.N.Ends\ONEToDiskImage` | `docs/source/annotated/SD.ODDS.N.Ends\ONEToDiskImage.md` | - | 76 |
| 10.82 | `SD.ODDS.N.Ends\SetLoadName.c` | `docs/source/annotated/SD.ODDS.N.Ends\SetLoadName.c.md` | - | 142 |
| 10.83 | `SD.ODDS.N.Ends\SetLoadName.make` | `docs/source/annotated/SD.ODDS.N.Ends\SetLoadName.make.md` | - | 24 |
| 10.84 | `SD.ODDS.N.Ends\SetStart.data` | `docs/source/annotated/SD.ODDS.N.Ends\SetStart.data.md` | - | 1 |
| 10.85 | `SD.ODDS.N.Ends\TBoxMiscToDiskImage` | `docs/source/annotated/SD.ODDS.N.Ends\TBoxMiscToDiskImage.md` | - | 69 |
| 10.86 | `SD.ODDS.N.Ends\ToolboxToDiskImage` | `docs/source/annotated/SD.ODDS.N.Ends\ToolboxToDiskImage.md` | - | 117 |
| 10.87 | `SD.ODDS.N.Ends\setRevisionName` | `docs/source/annotated/SD.ODDS.N.Ends\setRevisionName.md` | - | 103 |
| 10.88 | `SD.ODDS.N.Ends\synthLABToDiskImage` | `docs/source/annotated/SD.ODDS.N.Ends\synthLABToDiskImage.md` | - | 84 |
| 10.89 | `ToolBoxMisc\FindFileGS\DAInterface.asm` | `docs/source/annotated/ToolBoxMisc\FindFileGS\DAInterface.asm.md` | - | 215 |
| 10.90 | `ToolBoxMisc\FindFileGS\FindFile` | `docs/source/annotated/ToolBoxMisc\FindFileGS\FindFile.md` | - | 146 |
| 10.91 | `ToolBoxMisc\FindFileGS\FindFileDA.p` | `docs/source/annotated/ToolBoxMisc\FindFileGS\FindFileDA.p.md` | - | 626 |
| 10.92 | `ToolBoxMisc\FindFileGS\Findfile.rez` | `docs/source/annotated/ToolBoxMisc\FindFileGS\Findfile.rez.md` | - | 274 |
| 10.93 | `ToolBoxMisc\FindFileGS\MakeFile` | `docs/source/annotated/ToolBoxMisc\FindFileGS\MakeFile.md` | - | 40 |
| 10.94 | `ToolBoxMisc\FindFileGS\ProcessLevel.asm` | `docs/source/annotated/ToolBoxMisc\FindFileGS\ProcessLevel.asm.md` | - | 2990 |
| 10.95 | `ToolBoxMisc\ReadMeFiles\Read.Me` | `docs/source/annotated/ToolBoxMisc\ReadMeFiles\Read.Me.md` | - | 212 |
| 10.96 | `ToolBoxMisc\ReadMeFiles\Read.Me.r` | `docs/source/annotated/ToolBoxMisc\ReadMeFiles\Read.Me.r.md` | - | 16 |
| 10.97 | `ToolBoxMisc\ReadMeFiles\Read.Me.text` | `docs/source/annotated/ToolBoxMisc\ReadMeFiles\Read.Me.text.md` | - | 90 |
| 10.98 | `ToolBoxMisc\ReadMeFiles\Shortcuts.r` | `docs/source/annotated/ToolBoxMisc\ReadMeFiles\Shortcuts.r.md` | - | 225 |
| 10.99 | `ToolBoxMisc\ReadMeFiles\Shortcuts.text` | `docs/source/annotated/ToolBoxMisc\ReadMeFiles\Shortcuts.text.md` | - | 252 |
| 10.100 | `ToolBoxMisc\ReadMeFiles\Whats.New.r` | `docs/source/annotated/ToolBoxMisc\ReadMeFiles\Whats.New.r.md` | - | 23 |
| 10.101 | `ToolBoxMisc\ReadMeFiles\Whats.New.text` | `docs/source/annotated/ToolBoxMisc\ReadMeFiles\Whats.New.text.md` | - | 61 |
| 10.102 | `ToolBoxMisc\ReadMeFiles\makefile` | `docs/source/annotated/ToolBoxMisc\ReadMeFiles\makefile.md` | - | 31 |
| 10.103 | `ToolBoxMisc\ReadMeFiles\read.me.makeout` | `docs/source/annotated/ToolBoxMisc\ReadMeFiles\read.me.makeout.md` | - | 6 |
| 10.104 | `ToolBoxMisc\Teach\AboutBox.P` | `docs/source/annotated/ToolBoxMisc\Teach\AboutBox.P.md` | - | 220 |
| 10.105 | `ToolBoxMisc\Teach\FindNext.asm` | `docs/source/annotated/ToolBoxMisc\Teach\FindNext.asm.md` | - | 598 |
| 10.106 | `ToolBoxMisc\Teach\MacRez.asm` | `docs/source/annotated/ToolBoxMisc\Teach\MacRez.asm.md` | - | 2216 |
| 10.107 | `ToolBoxMisc\Teach\MakeFile` | `docs/source/annotated/ToolBoxMisc\Teach\MakeFile.md` | - | 123 |
| 10.108 | `ToolBoxMisc\Teach\Teach` | `docs/source/annotated/ToolBoxMisc\Teach\Teach.md` | - | 330 |
| 10.109 | `ToolBoxMisc\Teach\Teach.Macros` | `docs/source/annotated/ToolBoxMisc\Teach\Teach.Macros.md` | - | 134 |
| 10.110 | `ToolBoxMisc\Teach\teach.p` | `docs/source/annotated/ToolBoxMisc\Teach\teach.p.md` | - | 111 |
| 10.111 | `ToolBoxMisc\Teach\teach.r` | `docs/source/annotated/ToolBoxMisc\Teach\teach.r.md` | - | 1252 |
| 10.112 | `ToolBoxMisc\Teach\temp` | `docs/source/annotated/ToolBoxMisc\Teach\temp.md` | - | 21 |
| 10.113 | `ToolBoxMisc\Teach\uEvent.inc.p` | `docs/source/annotated/ToolBoxMisc\Teach\uEvent.inc.p.md` | - | 387 |
| 10.114 | `ToolBoxMisc\Teach\uEvent.p` | `docs/source/annotated/ToolBoxMisc\Teach\uEvent.p.md` | - | 53 |
| 10.115 | `ToolBoxMisc\Teach\uGlobals.inc.p` | `docs/source/annotated/ToolBoxMisc\Teach\uGlobals.inc.p.md` | - | 38 |
| 10.116 | `ToolBoxMisc\Teach\uGlobals.p` | `docs/source/annotated/ToolBoxMisc\Teach\uGlobals.p.md` | - | 128 |
| 10.117 | `ToolBoxMisc\Teach\uImport.inc.p` | `docs/source/annotated/ToolBoxMisc\Teach\uImport.inc.p.md` | - | 1154 |
| 10.118 | `ToolBoxMisc\Teach\uImport.p` | `docs/source/annotated/ToolBoxMisc\Teach\uImport.p.md` | - | 55 |
| 10.119 | `ToolBoxMisc\Teach\uMenu.inc.p` | `docs/source/annotated/ToolBoxMisc\Teach\uMenu.inc.p.md` | - | 621 |
| 10.120 | `ToolBoxMisc\Teach\uMenu.p` | `docs/source/annotated/ToolBoxMisc\Teach\uMenu.p.md` | - | 56 |
| 10.121 | `ToolBoxMisc\Teach\uPrint.inc.p` | `docs/source/annotated/ToolBoxMisc\Teach\uPrint.inc.p.md` | - | 172 |
| 10.122 | `ToolBoxMisc\Teach\uPrint.p` | `docs/source/annotated/ToolBoxMisc\Teach\uPrint.p.md` | - | 52 |
| 10.123 | `ToolBoxMisc\Teach\uUtils.inc.p` | `docs/source/annotated/ToolBoxMisc\Teach\uUtils.inc.p.md` | - | 237 |
| 10.124 | `ToolBoxMisc\Teach\uUtils.p` | `docs/source/annotated/ToolBoxMisc\Teach\uUtils.p.md` | - | 74 |
| 10.125 | `ToolBoxMisc\Teach\uWindow.inc.p` | `docs/source/annotated/ToolBoxMisc\Teach\uWindow.inc.p.md` | - | 1350 |
| 10.126 | `ToolBoxMisc\Teach\uWindow.p` | `docs/source/annotated/ToolBoxMisc\Teach\uWindow.p.md` | - | 68 |
| 10.127 | `ToolBoxMisc\uGlobals.p` | `docs/source/annotated/ToolBoxMisc\uGlobals.p.md` | - | 86 |

---

## ROM Reference Locations

For ROM-resident files, summaries go here:

| Bank | Component | ROM Reference Path |
|------|-----------|-------------------|
| $FC | adb_manager | `docs/rom/bank_fc/adb_manager/` |
| $FC | dialog_manager | `docs/rom/bank_fc/dialog_manager/` |
| $FC | font_manager | `docs/rom/bank_fc/font_manager/` |
| $FC | line_edit | `docs/rom/bank_fc/line_edit/` |
| $FC | list_manager | `docs/rom/bank_fc/list_manager/` |
| $FC | memory_manager | `docs/rom/bank_fc/memory_manager/` |
| $FC | sane | `docs/rom/bank_fc/sane/` |
| $FC | scheduler | `docs/rom/bank_fc/scheduler/` |
| $FC | scrap_manager | `docs/rom/bank_fc/scrap_manager/` |
| $FC | sound_manager | `docs/rom/bank_fc/sound_manager/` |
| $FD | ace | `docs/rom/bank_fd/ace/` |
| $FD | animation | `docs/rom/bank_fd/animation/` |
| $FD | control_manager | `docs/rom/bank_fd/control_manager/` |
| $FD | menu_manager | `docs/rom/bank_fd/menu_manager/` |
| $FD | midi | `docs/rom/bank_fd/midi/` |
| $FD | midisynth | `docs/rom/bank_fd/midisynth/` |
| $FD | noteseq | `docs/rom/bank_fd/noteseq/` |
| $FD | notesynth | `docs/rom/bank_fd/notesynth/` |
| $FD | printmgr | `docs/rom/bank_fd/printmgr/` |
| $FD | quickdraw | `docs/rom/bank_fd/quickdraw/` |
| $FD | stdfile | `docs/rom/bank_fd/stdfile/` |
| $FD | textedit | `docs/rom/bank_fd/textedit/` |
| $FD | window_manager | `docs/rom/bank_fd/window_manager/` |
| $FE | common | `docs/rom/bank_fe/common/` |
| $FE | desk_manager | `docs/rom/bank_fe/desk_manager/` |
| $FE | event_manager | `docs/rom/bank_fe/event_manager/` |
| $FE | integer_math | `docs/rom/bank_fe/integer_math/` |
| $FE | misc_tools | `docs/rom/bank_fe/misc_tools/` |
| $FE | quickdraw | `docs/rom/bank_fe/quickdraw/` |
| $FE | text_tools | `docs/rom/bank_fe/text_tools/` |
| $FE | tool_locator | `docs/rom/bank_fe/tool_locator/` |
| $FF | ad35_driver | `docs/rom/bank_ff/ad35_driver/` |
| $FF | applesoft | `docs/rom/bank_ff/applesoft/` |
| $FF | atalk | `docs/rom/bank_ff/atalk/` |
| $FF | buildffrom | `docs/rom/bank_ff/buildffrom/` |
| $FF | diagnostics | `docs/rom/bank_ff/diagnostics/` |
| $FF | firmware_equates_aii | `docs/rom/bank_ff/firmware_equates_aii/` |
| $FF | firmware_macros_aii | `docs/rom/bank_ff/firmware_macros_aii/` |
| $FF | monitor | `docs/rom/bank_ff/monitor/` |
| $FF | serial | `docs/rom/bank_ff/serial/` |
| $FF | smartport | `docs/rom/bank_ff/smartport/` |

---

## Summary by Phase

| Phase | Description | Files | Lines | % of Total |
|-------|-------------|-------|-------|------------|
| 1 | Critical Infrastructure | 9 | 9,268 | 1% |
| 2 | Bank $FF Firmware | 58 | 52,174 | 4% |
| 3 | Bank $FE Core Tools | 74 | 90,926 | 5% |
| 4 | Bank $FD UI Managers | 86 | 108,417 | 6% |
| 5 | Bank $FC System Managers | 53 | 61,467 | 4% |
| 6 | Additional Toolbox | 243 | 219,876 | 17% |
| 7 | GS.OS Core | 63 | 137,970 | 4% |
| 8 | GS.OS Drivers & Net | 282 | 258,084 | 20% |
| 9 | A.U.G Applications | 420 | 307,040 | 30% |
| 10 | Miscellaneous | 127 | 138,394 | 9% |
| **Total** | | **1415** | **1,383,616** | **100%** |