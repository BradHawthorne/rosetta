# Community Post Draft — Apple II / Apple IIGS Facebook Groups

## Post Title
Rosetta: An open-source Apple IIgs/65816 toolchain with automated source recovery and ROM explorer — looking for community input

---

## Post Body

I've been working on an open-source toolchain for the Apple IIgs and 65816 platform called **Rosetta**, and I'd love to get input from the community on where to take it next.

Rosetta is a cross-platform toolchain (Windows/Mac/Linux) that includes an assembler, linker, disassembler, resource compiler, disk image tools, and a dedicated ROM explorer. The two pieces I'm most excited about are **CIDAR** and **romiigs**.

---

### CIDAR — Automated Source Recovery

**CIDAR** (Context-Informed Disassembly and Automated Recovery) takes a raw Apple II binary and produces structured, reassemblable source code. You provide the load address and CPU type; CIDAR handles the analysis.

Here's what it does with a 16KB Apple II game binary (ABM by Muse Software, 1980):

**Auto-generated equates** — recognizes hardware I/O, Monitor ROM, Applesoft ROM, zero-page usage, and keyboard constants:

```
; --- Hardware I/O ---
KBD          EQU $C000
SPKR         EQU $C030

; --- Monitor ROM ---
HOME         EQU $FC58
WAIT         EQU $FCA8

; --- Applesoft BASIC ROM ---
FADD         EQU $E7BE
FMULT        EQU $E97F

; --- Constants ---
KEY_ESC      EQU $9B
KEY_SPACE    EQU $A0
KEY_RETURN   EQU $8D

; --- DP Variables ---
zp_ptr_0C    EQU $0C      ; Pointer (indirect 5x, r:5 w:0)
zp_ptr_0C_hi EQU $0D      ; Pointer high byte (pair with $0C)
```

**Named functions with call summaries and branch annotations** — pattern-based naming from hardware access, ROM calls, and structural analysis. Compare/branch sequences are annotated with what they're actually checking:

```
; ---------------------------------------------------------------------------
; check_value  [2 calls]
;   Called by: data_001AE1, check_value_L3
;   Keys: KEY_SPACE, KEY_LEFT, KEY_RIGHT, KEY_RETURN
; ---------------------------------------------------------------------------
check_value cmp  #$80
            bcc  check_value_L1  ; if A < $80
            cmp  #KEY_SPACE
            bcs  check_value_L1  ; if A >= KEY_SPACE
            cmp  #KEY_LEFT
            beq  check_value_L1  ; if A == KEY_LEFT
            cmp  #KEY_RIGHT
            beq  check_value_L1  ; if A == KEY_RIGHT
            cmp  #KEY_RETURN
            beq  check_value_L1  ; if A == KEY_RETURN
            and  #MASK_NORMAL
check_value_L1 rts
```

**Inline parameter detection** — many Apple II programs embed data immediately after JSR instructions using a TSX+LDA $0103,X idiom. CIDAR detects this pattern, classifies the inline bytes as data, and recovers the text:

```
            jsr  move_data       ; call with inline string
            ASC     "      COPYRIGHT 1980, MUSE SOFTWARE"
            ASC     "          ALL RIGHTS RESERVED"
            ASC     "         PRESS A KEY TO START."
            ; execution continues here after the string
```

**Section grouping and HGR/FP recognition:**

```
; ===========================================================================
; DISPLAY (71 functions)
; ===========================================================================

get_value_2 ldy  #$FF
            jsr  SETHCOL         ; Call $00F6EC(A, X, Y)
            jsr  HPOSN           ; Call $00F411(A, X, Y)
```

**Quality dashboard:**

```
; === Source Recovery Quality Report ===
; Binary:     16384 bytes (4091 code, 12293 data)
; Functions:  79 total, 80 named (101%)
; Equates:    106 substituted
; Strings:    76 detected
; Conditions: 95 branch annotations
; Overall:    [*****] (5/5)
```

The recovered source **round-trips to byte-identical output** — assemble it back with asmiigs and the binary matches exactly. Verified on all 10 test binaries below.

**Tested on 10 real Apple II binaries with zero crashes:**

| Title | Size | Score | Functions | Equates | Strings |
|-------|------|-------|-----------|---------|---------|
| ABM (Muse 1980) | 16KB | 5/5 | 79 | 106 | 76 |
| Mystery House (Sierra 1980) | 30KB | 5/5 | 67 | 77 | 392 |
| Akalabeth+ (Garriott) | 35KB | 5/5 | 154 | 153 | 352 |
| Ultima III EXOD | 26KB | 4/5 | 22 | 68 | 165 |
| Locksmith 4.1 | 20KB | 5/5 | 8 | 106 | 256 |
| Chuck Yeager Flight Trainer | 30KB | 4/5 | 5 | 138 | 351 |
| Back It Up III | 23KB | 4/5 | 29 | 181 | 395 |
| Apple Logo MAIN | 28KB | 5/5 | 8 | 118 | 247 |
| Genetic Drift | 13KB | 3/5 | 2 | 66 | 190 |
| Alge-Blaster MFORTH | 30KB | 5/5 | 2 | 53 | 88 |

---

### romiigs — Apple IIgs ROM Explorer

The other major piece is **romiigs**, a dedicated GUI application for Apple IIgs ROM archaeology. Where a generic hex editor sees 256KB of anonymous data, romiigs sees firmware components, toolbox calls, and hardware register access.

**What it does:**
- **Component-aware navigation** — Knows the layout of ROM 01, ROM 03, and ROM 04 (Mark Twain). Automatically identifies the 16 firmware components (Serial, SmartPort, Monitor, AD3.5 Driver, QuickDraw, Memory Manager, Sound Manager, etc.) with their boundaries and entry points.
- **65816-aware disassembly** — 256-opcode, 25-addressing-mode disassembler with M/X/E flag tracking. This matters because the 65816 has variable-width instructions depending on processor mode — get the flags wrong and your disassembly is garbage. romiigs tracks flag state through REP/SEP instructions and across branches.
- **Six types of auto-comments** — Hardware I/O register names ($C000-$C0FF), Toolbox call decoding (LDX #$xxxx / JSL $E10000 pattern), GS/OS and ProDOS system calls, processor mode changes, common idioms (PHB/PHK/PLB), and branch context.
- **Automatic region classification** — Six prioritized heuristic detectors (vectors, fill regions, strings, code, tables, pointers) classify every byte as one of 19 region types. Results are color-coded in an interactive memory map.
- **AI-assisted annotation** — Connect to a local Ollama LLM instance and romiigs will generate per-instruction annotations using the toolbox documentation as context. The AI chunks at function boundaries, builds context-aware prompts, and presents results in an accept/edit/reject review workflow. You stay in control of what gets saved.
- **ROM comparison** — Side-by-side component-aware diffing between ROM versions with match percentages, IPS/BPS patch export.
- **Toolbox documentation** — 21 API reference files covering the major toolbox managers in ROM 04 (Memory Manager, QuickDraw, Event Manager, Window Manager, etc.) with architecture diagrams, stack frame layouts, and source file correlation.
- **Rosetta integration** — Import listing files from the assembler, validate assembled source against ROM binary, round-trip to verify byte-identical reassembly.

**Built with:** Python 3.10+ and PySide6 (Qt). 1,126 tests passing across 33 test files. ~67,600 lines of code.

**Current state:** romiigs is functional for ROM analysis and annotation. The GUI, detection engine, disassembler, and AI annotation pipeline all work. The main gap is that it hasn't been used by anyone outside the project yet — community feedback on workflow and priorities would be very valuable.

---

### The Full Toolchain

Beyond CIDAR and romiigs, Rosetta includes:

- **asmiigs** (assembler) — MPW/ORCA-M-compatible syntax with broad directive support, validated against GS/OS ROM source. Smart branching (BRAS), expression functions, numeric underscore separators, PHASE/DEPHASE code phasing, structured loops, macro preprocessor.
- **linkiigs** (linker) — OMF v2.1 output, relocatable and absolute segments, library search, incremental linking support.
- **reziigs** (resource compiler) — Generates native Apple IIgs resource forks from Rez source files.
- **diskiigs** (disk image tools) — 2IMG, ProDOS order, NIB, SHK format support. SmartPort info/extract/build/verify. Sector-level access.
- **lspiigs** (language server) — Diagnostics, code completion, hover info, symbols, and semantic tokens for 65816 assembly in VS Code or any LSP-compatible editor.
- **cciigs** (C compiler) and **pciigs** (Pascal compiler) — Shared backend targeting 65816 via p-code IR. Together they pass 400+ automated tests (unit + end-to-end).

All C tools build with CMake. 50/50 automated tests passing across the toolchain.

---

### What's Still In Progress (Setting Expectations)

This is a **developer preview**, not a finished product. Here's what you should know:

- **The C and Pascal compilers can't produce runnable programs yet.** They generate 65816 assembly and pass automated tests, but they aren't linked to the ORCA runtime libraries. You can't compile a C program and run it on your IIgs today. This is a major gap I'm actively working on.
- **WOZ disk format is not supported.** If your disk images are in WOZ format, diskiigs can't read them yet.
- **CIDAR has been validated on a handful of real Apple II binaries** (ABM, Genetic Drift, and some ROM source). More titles — especially ones with unusual coding techniques, copy protection, or self-modifying code — would help find edge cases.
- **No prebuilt binaries.** You need CMake and a C compiler (MSVC, GCC, or Clang) to build the C tools, and Python 3.10+ with PySide6 for romiigs.
- **romiigs hasn't been tested outside the project.** The UI works, but it hasn't had real users yet. Expect rough edges.
- **Known bugs are tracked and fixed systematically.** 14 hardening iterations completed so far, covering codegen, validation integrity, and assembler correctness. No known critical bugs remain in the tested areas.

---

### What I'd Love From the Community

1. **Apple II binaries to test** — If you have games, utilities, or other binaries you'd like to see decompiled, I'd love to run them through CIDAR. Different coding styles, protection schemes, and eras of software would help stress-test the pipeline. I can share the recovered output with you.
2. **ROM images for romiigs** — If you have ROM dumps (especially ROM 01 or unusual variants), they'd help validate the detection and annotation pipeline.
3. **Feature priorities** — What matters most to you? Better disassembly? Working C/Pascal compilers? More disk formats? ProDOS filesystem support? Better romiigs UI?
4. **Bug reports and feedback** — If you build it and try it, I want to hear what breaks, what's confusing, and what's missing.
5. **Domain expertise** — Anyone familiar with ORCA/M, MPW, GS/OS internals, the Toolbox, or Apple II copy protection, your knowledge would be incredibly valuable for validation and feature design.

**Source code:** https://github.com/BradHawthorne/rosetta
**Windows binaries:** https://github.com/BradHawthorne/rosetta/releases (640KB zip — includes asmiigs, deasmiigs, linkiigs, diskiigs, reziigs, cciigs, pciigs)

Preview Release License (free to use and evaluate; redistribution and derivative works require written consent — see LICENSE). Built with CMake (C tools) and Python/PySide6 (romiigs). Cross-platform: Windows, macOS, Linux.

---

## Suggested Images/Screenshots

1. The equate block (first 80 lines of CIDAR output) — shows the breadth of auto-recognition
2. A function with branch condition comments and KEY_* names — shows readability vs raw disassembly
3. The quality dashboard — shows the 5-star rating and metrics
4. romiigs memory map view showing color-coded ROM component regions
5. romiigs disassembly view with auto-comments (Toolbox call decoding, hardware I/O)
6. romiigs AI annotation review workflow (accept/edit/reject dialog)
7. Side-by-side: raw hex dump vs. CIDAR recovered source for the same address range

## Posting Notes

- Post to both Apple II Enthusiasts and Apple IIGS Enthusiasts groups
- Lead with the CIDAR demo output — it's visually compelling and immediately shows value
- romiigs screenshots will resonate with the IIgs group specifically
- The "what I'd love from the community" section is the real call to action
- Be prepared for questions about: ORCA compatibility, Merlin syntax support, comparison to existing tools (Orca/M, Merlin32, cc65)
- Expected pushback: "why not contribute to cc65 instead?" — answer: different goals (IIgs-native OMF output, source recovery, ROM archaeology)
