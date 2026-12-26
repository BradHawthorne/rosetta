# GS Memory Map

## Overview

This is the master address-space reference for the Apple IIgs. It catalogs the
full 24-bit range the 65816 can reach — $00/0000 through $FF/FFFF — as the
machine is organized on ROM 01 and ROM 03 systems (the later ROM 04 development
variant shares the same layout). The map covers where RAM, ROM, and I/O live;
where the hardware softswitches sit; and where the operating system and toolbox
park their working variables. Use it as the single place to look up a bank and
offset and learn what the firmware, GS/OS, and the toolbox expect to find there.

## Document Purpose

This reference answers, for any 24-bit address:

- **Hardware registers** — every softswitch in the $C000-$C0FF page and how it
  behaves on read versus write.
- **Memory regions** — a bank-by-bank breakdown of application RAM, the Mega II
  slow-RAM banks, ROM, and the I/O window.
- **System variables** — GS/OS globals, Desk Manager and Scheduler state, and
  toolbox scratch storage.
- **Entry points** — F8-ROM routines, firmware vectors, the toolbox dispatcher,
  and the GS/OS System Service table.
- **Compatibility** — the Apple II / IIe legacy regions carried forward on the
  IIgs and where their softswitch equivalents now sit.

## Notation

Individual entries use a compact, fixed-column form:

```
BB/AAAA  type  LABEL  description
```

- `BB` — bank number, `00`-`FF`.
- `AAAA` — the 16-bit offset inside that bank, `0000`-`FFFF`.
- `type` — the access width or kind: `byte`, `word`, `long`, `jmp`, `entry`, or
  a range such as `$2000-$9FFF`.
- `LABEL` — the symbolic mnemonic conventionally used for the address; where a
  matching name exists in the GS/OS or toolbox equate files, this is that name.
- Trailing notes introduced with `;;` add clarifying context for an entry.

## Address-Space Summary

The 65816's 24-bit bus divides into a small number of functionally distinct
regions. Banks $00-$7F and $80-$DF are "fast" RAM clocked at the machine's
2.8 MHz rate; banks $E0-$E1 are the Mega II "slow" RAM clocked at 1 MHz and are
the banks the display hardware actually scans; banks $FC-$FF are ROM.

| Bank range | Role | Notes |
|------------|------|-------|
| $00 | Main bank 0 | Zero page, stack, text/graphics pages, I/O window, language-card / ROM overlay |
| $01 | Main bank 1 (auxiliary) | Alternate zero page, 80-column columns, optional shadowed graphics, GS/OS System Service table |
| $02-$7F | Fast application RAM | Managed by the Memory Manager; code and data for GS/OS, the Finder, and applications |
| $80-$DF | Expansion RAM | Additional fast RAM, up to the 8 MB ceiling |
| $E0 | Slow RAM (Mega II) bank 0 | Displayed 40/80-column text, alternate graphics pages, toolbox/system state |
| $E1 | Slow RAM (Mega II) bank 1 | Super Hi-Res buffer, scan-line control bytes, palettes, toolbox vectors, battery-RAM mirror |
| $FC-$FF | ROM | Toolbox, firmware, drivers, slot ROMs, CPU vectors (256 KB on ROM 03, 128 KB on ROM 01) |

## Bank $00 — Main Bank (Zero Bank)

The first 64 KB bank holds the processor's fastest-to-reach storage and the
legacy Apple II layout the machine boots into.

| Offset | Contents |
|--------|----------|
| $0000-$00FF | Zero page (direct page): system variables, Monitor scratch, I/O hooks |
| $0100-$01FF | Hardware stack (page one) |
| $0200-$02FF | Keyboard / GETLN input buffer |
| $0300-$03CF | Free "page three" for user programs |
| $03D0-$03FF | System vectors — BRK, Reset, IRQ, and the Applesoft ampersand hook |
| $0400-$07FF | 40-column text screen / lo-res graphics page 1 |
| $07F8 | MSLOT — the current slot's high-ROM select byte |
| $0800-$1FFF | Text page 2 / free RAM |
| $2000-$3FFF | Hi-res graphics page 1 |
| $4000-$5FFF | Hi-res graphics page 2 |
| $0800-$BFFF | Application memory under the Memory Manager (overlaps the graphics pages above) |
| $B9F0-$BFFF | GS/OS globals and the system stack |
| $BF00-$BFFF | ProDOS 8 global page — the MLI entry vector ($BF00, a `JMP` to the MLI) plus filesystem globals (date/time stamp, device-driver address table, active-device count/list, memory bitmap, machine-ID and slot bytes, prefix pointer, kernel-version byte) |
| $C000-$CFFF | I/O window — softswitches ($C000-$C0FF) and slot ROMs ($C100-$CFFF) |
| $D000-$FFFF | Language-card RAM or the ROM overlay, selectable |

### Zero-Page Allocation

The direct page is partitioned by convention among the resident subsystems:

| Offset | Owner |
|--------|-------|
| $00-$0F | Monitor scratch |
| $10-$1F | ProDOS scratch |
| $20-$2F | DOS 3.3 scratch |
| $30-$3F | Free |
| $40-$4F | ProDOS / I/O |
| $50-$7F | Applesoft variables |
| $80-$9F | Applesoft pointers |
| $A0-$AF | Applesoft scratch |
| $B0-$FF | Free for applications |

## Bank $01 — Main Bank 1 (Auxiliary)

Bank $01 mirrors bank $00's low structure for the auxiliary memory the Apple II
80-column and double-hi-res modes need, and it carries the GS/OS entry table.

| Offset | Contents |
|--------|----------|
| $0000-$01FF | Auxiliary zero page and stack |
| $0400-$07FF | 80-column text — the odd/alternate column bytes |
| $2000-$9FFF | Super Hi-Res shadow window (fast-RAM side of the shadowed pair) |
| $FC00-$FFFF | GS/OS System Service vector table (see below) |

## Banks $02-$7F and $80-$DF — Fast RAM

Everything above the two main banks and below the ROM is general-purpose fast
RAM handed out by the Memory Manager. Banks $02-$7F are always the first pool
allocated; $80-$DF is expansion territory that fills in as more RAM is
installed, up to the architectural 8 MB limit. Application code, GS/OS, the
Finder, loaded tools, and data blocks all live here as movable handles.

## Banks $E0-$E1 — Slow RAM (Mega II)

The two Mega II banks run at 1 MHz and are the banks the video circuitry reads
directly, so the display buffers and a large amount of system state live here.

### Bank $E0

| Offset | Contents |
|--------|----------|
| $E0/0000-$E0/03FF | Alternate (auxiliary) zero page |
| $E0/0400-$E0/07FF | Displayed 40-column text — the hardware scans this copy |
| $E0/0800-$E0/1CFF | Toolbox data area |
| $E0/1D00-$E0/1DFF | System-state page — Desk Manager and Scheduler variables |
| $E0/1DDE | schActive — Scheduler active flag |
| $E0/1DDF-$E0/1DEE | taskque — Scheduler task queue (16 bytes; four 4-byte task pointers) |
| $E0/1DEF | Task count minus one ($FF = queue empty) |
| $E0/1E00-$E0/1FFF | QuickDraw II vector table (StdXXX drawing vectors; ShieldCursor/UnshieldCursor public, remainder private) |
| $E0/2000-$E0/3FFF | Alternate hi-res page 1 |
| $E0/4000-$E0/5FFF | Alternate hi-res page 2 |
| $E0/2000-$E0/BFFF | System / toolbox / application use |

### Bank $E1

| Offset | Contents |
|--------|----------|
| $E1/0000 | Toolbox dispatcher entry (JSL target for every tool call) |
| $E1/0000-$E1/0067 | Toolbox dispatch vectors |
| $E1/0064 | IncBusyFlg vector |
| $E1/0068 | DecBusyFlg vector |
| $E1/00A8 | pro16mli — GS/OS System Call Manager entry (the JSL target for every GS/OS call; inline style `JSL $E100A8` / `DC.W` call number / `DC.L` parameter-block pointer) |
| $E1/00B0 | GS/OS stack-parameter call entry (push call number and parameter pointer, then JSL) |
| $E1/00FD-$E1/00FE | BusyFlag — the toolbox re-entrancy counter |
| $E1/0180 | ToBusyStrip vector |
| $E1/02C0-$E1/03BF | BRAMBUFFER — 256-byte firmware mirror of battery RAM |
| $E1/2000-$E1/9CFF | Super Hi-Res pixel buffer (32,000 bytes) |
| $E1/9D00-$E1/9DC7 | Scan-Line Control Bytes (200 SCBs, one per displayed line) |
| $E1/9E00-$E1/9FFF | Color palettes (16 palettes x 16 colors x 2 bytes = 512 bytes) |
| $E1/A000-$E1/FFFF | Toolbox / free |
| $E1/DC00-$E1/DFFF | GQuit workspace — the System Call Manager quit handler's Bank $E1 segment; GQuit keeps its stack at $00/BB00-$00/BCFF and owns Memory Manager User ID $3200 |

## Super Hi-Res Display Region

The Super Hi-Res screen is the defining IIgs display, laid out entirely inside
bank $E1.

- **Pixel data** — $E1/2000-$E1/9CFF, 32,000 bytes arranged as 200 lines of 160
  bytes. In 320 mode each byte packs two 4-bit pixels; in 640 mode each byte
  packs four 2-bit pixels.
- **Scan-Line Control Bytes** — $E1/9D00-$E1/9DC7, one control byte per line:
  - bit 7 — 640 mode when set, 320 mode when clear
  - bit 6 — per-line interrupt enable
  - bit 5 — fill mode
  - bits 0-3 — which of the 16 palettes this line draws from
- **Color tables** — $E1/9E00-$E1/9FFF, 16 palettes of 16 entries. Each entry is
  a 16-bit `$0RGB` value with 4 bits per channel.

### Shadowing

Bank $01 can shadow bank $E1 so that writes into the fast-RAM copy are mirrored
into the slow-RAM display buffer automatically. Writes to $01/2000-$01/9FFF
propagate to $E1/2000-$E1/9FFF, letting bank $00 code touch the screen at full
speed while the video hardware still reads the slow-RAM side. The behavior is
armed through the SHADOW register at $C035.

## Banks $FC-$FF — ROM

The top 256 KB (128 KB on ROM 01) is the system ROM: four 64 KB banks holding
the toolbox, firmware, drivers, slot ROMs, and the processor's reset/interrupt
vectors.

### Bank $FC — Core Toolbox

The tool-code blocks occupy these ROM 03 ranges (identical on ROM 04 — the two
banks are byte-for-byte the same, MD5 fingerprint `dbe41a805acef4f4`), listed in
address order:

| Range | Component | Tool # |
|-------|-----------|--------|
| $FC/0000-$FC/1FFF | Memory Manager | $02 |
| $FC/2000-$FC/4FFF | SANE (IEEE-754 floating point) | $0A |
| $FC/5000-$FC/5FFF | LineEdit | $14 |
| $FC/6000-$FC/7FFF | Dialog Manager | $15 |
| $FC/8000-$FC/87FF | Scrap Manager | $16 |
| $FC/8800-$FC/A7FF | Font Manager | $1B |
| $FC/A800-$FC/BFFF | Sound Manager (Ensoniq DOC) | $08 |
| $FC/C000-$FC/CFFF | ADB (Apple Desktop Bus) Manager | $09 |
| $FC/D000-$FC/D7FF | Scheduler | $07 |
| $FC/D800-$FC/E7FF | QuickDraw II font-rendering support | — |
| $FC/E800-$FC/EFFF | QuickDraw II extensions ("Kidding") | — |
| $FC/F000-$FC/FEFF | List Manager | $1C |
| $FC/FF00-$FC/FFFF | Misc Tools extension routines (Converter, InterruptState) | — |

The bank is fully packed. The font/extension helper code at $FC/D800-$FC/EFFF is
QuickDraw II support that spills over from bank $FE, and the $FC/FF00 tail holds
extension code for Misc Tools (Tool $03, whose main body is in bank $FE).

### Bank $FD — UI Managers

Bank $FD holds the desktop-interface managers, the Note Synthesizer and
Sequencer, and the ROM-resident AppleTalk stack (identical on ROM 04, MD5
fingerprint `528356bdc123a63b`), listed in address order:

| Range | Component | Tool # |
|-------|-----------|--------|
| $FD/0000-$FD/3FFF | Window Manager | $0E |
| $FD/4000-$FD/6FFF | Menu Manager | $0F |
| $FD/7000-$FD/AFFF | Control Manager | $10 |
| $FD/B000-$FD/BFFF | Tool Locator extensions (Message Center, StartStop, TextState) | — |
| $FD/C000-$FD/C7FF | ROM Data Manager | — |
| $FD/C800-$FD/D7FF | Note Synthesizer | $19 |
| $FD/D800-$FD/DFFF | Note Sequencer | $1A |
| $FD/E000-$FD/FFFF | AppleTalk protocol stack (LAP, DDP, ATP, NBP) | — |

QuickDraw II ($04), the Desk Manager ($05), and the Event Manager ($06) are
**not** in bank $FD — they live in bank $FE (below). QuickDraw Auxiliary
(QDAux), the Resource Manager, TextEdit, and the Print Manager are **not**
ROM-resident at all; they are loaded from disk and so have no fixed ROM range.

### Bank $FE — Toolbox Core

Bank $FE opens with the Tool Locator (the master dispatcher) and packs the
largest tool, QuickDraw II, alongside the remaining ROM tool sets and the shared
call-exit routines (identical on ROM 04, MD5 fingerprint `bf5adc093be8562f`),
listed in address order:

| Range | Component | Tool # |
|-------|-----------|--------|
| $FE/0000-$FE/0FFF | Tool Locator | $01 |
| $FE/1000-$FE/11FF | Tool Patch (runtime tool-patch mechanism) | — |
| $FE/1200-$FE/91FF | QuickDraw II | $04 |
| $FE/9200-$FE/A1FF | Misc Tools | $03 |
| $FE/A200-$FE/A9FF | Text Tools | $0C |
| $FE/AA00-$FE/B9FF | Desk Manager | $05 |
| $FE/BA00-$FE/C9FF | Event Manager | $06 |
| $FE/CA00-$FE/D1FF | Integer Math | $0B |
| $FE/D200-$FE/D5FF | Common exit routines (EndCall, ErrOut, BusyErr, Strip families) | — |
| $FE/D600-$FE/FDBB | Queue management (AddToQueue / DeleteFromQueue) | — |
| $FE/FDBC-$FE/FFFF | Unused fill ($00 bytes) | — |

The Tool Locator dispatches every toolbox call through its RAM vectors in bank
$E1 (the dispatcher entry documented above); its ROM code manages tool loading
and the Work Area Pointer Table. The Common routines at $FE/D200 are the shared
stack-cleanup and error-return tails that every tool call returns through, in
four families (EndCall, ErrOut, BusyErr, Strip).

### Bank $FF — Firmware and Vectors

Bank $FF is the firmware bank: serial and disk drivers, SmartPort, diagnostics,
the Monitor / control panel, the slot ROM images, and Applesoft BASIC. It is
about 81% byte-identical to ROM 04 — the AD 3.5" and SmartPort drivers carry the
largest revisions, while the Serial, Diagnostics, slot ROMs, video firmware, and
Applesoft blocks are unchanged. Ranges are listed in address order:

| Range | Component |
|-------|-----------|
| $FF/0000-$FF/1C05 | Serial driver (Z8530 SCC, ports 1 & 2) |
| $FF/1C06-$FF/1C08 | AppleTalk ROM stub (legacy-compatibility JMP) |
| $FF/1C09-$FF/33FF | Serial / AppleTalk data tables |
| $FF/3400-$FF/55FF | Apple 3.5" disk (GCR/MFM) driver |
| $FF/5600-$FF/63FF | SmartPort block-device firmware |
| $FF/6400-$FF/75FF | Diagnostics (power-on self test) |
| $FF/7600-$FF/BFFF | Monitor, control panel, mouse, and 80-column firmware |
| $FF/C000-$FF/C0FF | Slot 0 ROM (internal device space) |
| $FF/C100-$FF/C1FF | Slot 1 ROM (serial port 1 / modem) |
| $FF/C200-$FF/C2FF | Slot 2 ROM (serial port 2 / printer) |
| $FF/C300-$FF/C3FF | Slot 3 ROM (80-column video) |
| $FF/C400-$FF/C4FF | Slot 4 ROM (mouse) |
| $FF/C500-$FF/C5FF | Slot 5 ROM (SmartPort) |
| $FF/C600-$FF/C6FF | Slot 6 ROM (Disk II boot) |
| $FF/C700-$FF/C7FF | Slot 7 ROM (AppleTalk) |
| $FF/C800-$FF/CFFF | 80-column video expansion firmware ($C800-$CFFF window) |
| $FF/D000-$FF/FFFF | Applesoft BASIC interpreter |
| $FF/FFE0-$FF/FFFF | 65816 / 6502 CPU vectors (top of the bank) |

The reset / autostart handler and the classic F8-ROM Monitor entry sit near the
top of the bank at $FF/F800, and the CPU vectors occupy the final 32 bytes
($FF/FFE0-$FF/FFFF), broken out below.

### CPU Vectors ($FF/FFE4-$FF/FFFF)

| Address | Vector | Handler | Meaning |
|---------|--------|---------|---------|
| $FFFFE4 | NCOP | TONCOP | Native-mode COP instruction |
| $FFFFE6 | NBREAK | TONBREAK | Native-mode BRK |
| $FFFFE8 | NABORT | TONABORT | Native-mode ABORT |
| $FFFFEA | NNMI | NMI | Native-mode non-maskable interrupt |
| $FFFFEE | NIRQ | TONIRQ | Native-mode maskable interrupt |
| $FFFFF4 | ECOP | TOECOP | Emulation-mode COP |
| $FFFFF6 | CHKSUMTWEAK | — | ROM checksum adjustment byte |
| $FFFFF8 | EABORT | TOEABORT | Emulation-mode ABORT |
| $FFFFFA | ENMI | NMI | Emulation-mode non-maskable interrupt |
| $FFFFFC | ERESET | RESET | System reset |
| $FFFFFE | EBRKIRQ | TOEBRKIRQ | Emulation-mode IRQ or BRK |

### Slot ROM Map

Seen through the bank-$00 I/O window, each slot's firmware occupies a 256-byte
page, with a shared 2 KB expansion window at $C800-$CFFF:

| Slot | Page | Function |
|------|------|----------|
| 0 | $C000 | Language-card control |
| 1 | $C100 | Serial port 1 (modem) |
| 2 | $C200 | Serial port 2 (printer) |
| 3 | $C300 | 80-column video |
| 4 | $C400 | Mouse firmware |
| 5 | $C500 | SmartPort boot |
| 6 | $C600 | Disk II boot |
| 7 | $C700 | AppleTalk |
| — | $C800-$CFFF | Shared slot-ROM expansion window |

## I/O Space ($C000-$C0FF)

The 256-byte softswitch page is the control panel for the hardware. Many
locations behave differently on read versus write, and several read-side
switches only report their state through the high bit.

| Address | Name | Description |
|---------|------|-------------|
| $C000 | KBD / CLR80COL | Read keyboard data; write clears 80STORE |
| $C010 | KBDSTRB | Clear the keyboard strobe |
| $C019 | RDVBL | Vertical-blanking status; bit 7 = 1 during VBL (IIgs polarity). RDVBLBAR is the Apple IIe name, whose bit 7 = 0 during VBL (the sense is inverted between the two machines). |
| $C022 | TBCOLOR | Text foreground / background color |
| $C025 | KEYMODREG | Keyboard modifier flags / ADB status |
| $C026 | DATAREG | ADB data register |
| $C029 | NEWVIDEO | Super Hi-Res and new-video mode control |
| $C030 | SPKR | Speaker toggle |
| $C033 | CLOCKDATA | Real-time-clock / battery-RAM serial data |
| $C034 | CLOCKCTL | Clock control and border color |
| $C035 | SHADOW | RAM shadowing control |
| $C036 | CYAREG | Speed control (2.8 MHz vs 1 MHz) and configuration |
| $C03C-$C03F | DOC | Ensoniq Digital Oscillator Chip sound interface |
| $C068 | STATEREG | Consolidated memory-state control |

### Memory State Register ($C068)

The STATEREG byte gathers the classic Apple II bank-switch softswitches into one
readable/writable register:

| Bit | Name | Meaning |
|-----|------|---------|
| 7 | ALTZP | Alternate zero page / stack |
| 6 | PAGE2 | Display page 2 |
| 5 | RAMRD | Read from auxiliary memory |
| 4 | RAMWRT | Write to auxiliary memory |
| 3 | RDROM | Read ROM rather than language-card RAM |
| 2 | LCBANK2 | Language-card bank 2 select |
| 1 | ROMBANK | ROM bank select |
| 0 | INTCXROM | Internal $C1-$CF ROM enable |

### Language-Card Softswitches ($C080-$C08F)

The 12 KB at $D000-$FFFF in bank $00 is either the ROM overlay or switchable
language-card RAM. The $C08x reads set the configuration; $D000-$DFFF further
selects between two 4 KB banks:

| Switch | Read result | Write result | Bank |
|--------|-------------|--------------|------|
| $C080 | Read RAM | write-protected | 2 |
| $C081 | Read ROM | write RAM | 2 |
| $C082 | Read ROM | write-protected | 2 |
| $C083 | Read RAM | write RAM | 2 |
| $C088-$C08B | (as $C080-$C083) | | 1 |

## GS/OS System Service Vectors ($01/FC00)

GS/OS exposes its internal services to File System Translators (FSTs), device
drivers, and supervisory drivers as a fixed table of long (JSL-reachable)
vectors starting at $01/FC00. Every entry is four bytes apart. This is the
sanctioned interface — driver and FST code reaches the kernel here rather than
through hard-coded internal addresses.

| Address | Label | Service |
|---------|-------|---------|
| $01FC00 | dev_dispatcher | Call a device driver |
| $01FC04 | cache_find_blk | Look a block up in the disk cache |
| $01FC08 | cache_add_blk | Add a block to the cache |
| $01FC0C | cache_init | Initialize the cache |
| $01FC10 | cache_shutdn | Shut the cache down |
| $01FC14 | cache_del_blk | Remove one block from the cache |
| $01FC18 | cache_del_vol | Remove all of a volume's cached blocks |
| $01FC1C | alloc_seg | Allocate a memory segment |
| $01FC20 | release_seg | Release a memory segment |
| $01FC24 | alloc_vcr | Allocate a Volume Control Record |
| $01FC28 | release_vcr | Release a Volume Control Record |
| $01FC2C | alloc_fcr | Allocate a File Control Record |
| $01FC30 | release_fcr | Release a File Control Record |
| $01FC34 | swap_out | Swap memory out |
| $01FC38 | deref | Dereference a virtual pointer |
| $01FC3C | get_sys_gbuf | Get the system general buffer |
| $01FC40 | sys_exit | Return to the System Call Manager with a result |
| $01FC44 | sys_death | Fatal-error / system-death handler |
| $01FC48 | find_vcr | Find a Volume Control Record by name |
| $01FC4C | find_fcr | Find a File Control Record by reference number |
| $01FC50 | set_sys_speed | Set the CPU speed |
| $01FC54 | cache_flsh_def | Flush deferred cache blocks |
| $01FC58 | rename_vcr | Rename a volume record |
| $01FC5C | rename_fcr | Rename a file record |
| $01FC60 | get_vcr | Fetch a Volume Control Record by ID |
| $01FC64 | get_fcr | Fetch a File Control Record by ID |
| $01FC68 | lock_mem | Lock memory |
| $01FC6C | unlock_mem | Unlock memory |
| $01FC70 | move_info | Block memory move |
| $01FC74 | cvt_0to1 | Convert a class-0 string to class-1 |
| $01FC78 | cvt_1to0 | Convert a class-1 string to class-0 |
| $01FC7C | replace_80 | Character replacement helper |
| $01FC80 | to_b0_core | Copy into bank 0 |
| $01FC84 | gen_dispatch | Generated / general driver-core dispatch |
| $01FC88 | signal | Post a signal event |
| $01FC8C | get_sys_buf | Get the bank-0 buffer address |
| $01FC90 | set_disksw | Mark a disk as switched |
| $01FC94 | report_error | Report an error to the user |
| $01FC98 | mount_message | Display a volume-mount prompt |
| $01FC9C | full_error | Report a disk-full error |
| $01FCA0 | report_fatal | Report a fatal error |
| $01FCA4 | sup_drvr_disp | Dispatch to a supervisory driver |
| $01FCA8 | install_driver | Install a device driver |
| $01FCAC | get_boot_pfx | Get the boot-volume prefix |
| $01FCB0 | set_boot_pfx | Set the boot-volume prefix |

## Handle-Based Allocation and User IDs

Fast RAM in banks $02-$DF is not addressed by fixed location but handed out by
the Memory Manager as movable blocks. A **handle** is a pointer to a **master
pointer**, which in turn points at the block; the extra level of indirection
lets the Memory Manager relocate a block during compaction while updating only
the master pointer, so the handle an application holds never changes. Blocks
carry attribute bits (purge level 0-3, plus locked, fixed, fixed-bank,
fixed-address, resource, and no-special-memory flags) that constrain how the
manager may move or reclaim them. Ownership is tracked by 16-bit **User IDs** so
that all of a program's allocations can be disposed at once at shutdown. The
Memory Manager itself lives at $FC/0000 and is reached, like every tool, through
the dispatcher at $E1/0000.

### Memory Manager Error Codes

The Memory Manager returns errors in the $02xx range. Each carries a public
mnemonic together with the internal equate name from `mm.equates.asm`:

| Code | Name | Equate | Meaning |
|------|------|--------|---------|
| $0201 | MFullErr | memErr | Memory full — out of memory / allocation failed |
| $0202 | NilErr | nilHandleErr | Operation on a nil handle |
| $0203 | NotNilErr | memWZErr | Operation on a non-nil handle |
| $0204 | LockErr | memLockedErr | Operation on a locked block |
| $0205 | PurgeErr | memPurErr | Attempt to purge an unpurgeable block |
| $0206 | HandleErr | memAdrErr | Invalid handle |
| $0207 | IDErr | memIDErr | Invalid owner (User) ID |
| $0208 | AttrErr | memAtrErr | Invalid attributes |
| $0209 | OOMQueueDamaged | — | Out-of-memory handler queue is damaged |

## Historical Context

The IIgs memory map was accumulated by Apple's Apple II engineering group across
the System 6.0 / 6.0.1 development cycle. The reference table this document
descends from is attributed to Dave Lyons of Apple Developer Technical Support,
who maintained the companion IIgs technical tables (battery RAM, request codes,
message types, analyzer triggers) in the same period. The original was first
assembled around 25 January 1993 and revised through 11 November 1994, carrying
an internal "Apple Confidential" marking and a 1993-1994 Apple Computer, Inc.
copyright while it circulated inside the engineering group. Those dates,
version markers, and the engineer attribution are recorded here as historical
fact.

## Provenance and basis

The facts recorded here — ROM and RAM addresses, tool/type/error/request numbers, version
numbers, release dates, and the names of the Apple engineers who wrote this software — are not
copyrightable, and are set down with honored attribution to their Apple development-era origin
(long-abandoned Apple IIgs system software, ~1986–1993). The wording, structure, and descriptions
throughout are our own.

Numeric addresses and constants that also appear in our own in-tree ROM disassembly tables (under
`docs/rom/bank_*/` and the GS/OS equate tables under `docs/api/gsos/`) are corroborated there and
cited to those tables. Everything else — registry entries, version timelines, engineer rosters, and
descriptive context — is honored historical attribution to Apple's development-era documentation,
re-authored here in our own words rather than recovered from disassembly.

For example, the Scheduler system-state bytes at $E0/1DDE (`schActive`), $E0/1DDF (`taskque`), and
$E0/1DEF are corroborated against the equate table in `docs/rom/bank_fe/common_routines/EQUATES.md`.
Likewise:

- The Bank $FC-$FF tool and firmware ranges are taken from the verified ROM 03 bank-definition
  tables in `apps/romiigs/resources/rom_definitions/rom03_bank_fc.json`, `rom03_bank_fd.json`,
  `rom03_bank_fe.json`, and `rom03_bank_ff.json` (each MD5-fingerprinted against ROM 04, with which
  banks $FC-$FE are byte-identical and bank $FF is ~81% identical). The "Source Module → ROM Bank
  Mapping" table in `docs/rom/ORGANIZATION.md` assigns the same components to the same banks at a
  coarser, conceptual granularity; where its evenly-spaced addresses differ from the packed layout —
  as they do for the Menu Manager / Control Manager and Note Synthesizer / Sequencer boundaries in
  bank $FD, and across bank $FE — the per-component ranges in the bank-definition JSON are
  authoritative. The earlier evenly-spaced ranges in this document were schematic and did not reflect
  the packed ROM layout.
- The Memory Manager error codes and their `mm.equates.asm` mnemonics come from
  `docs/api/toolbox/source/MM/MM.md` (cross-checked against `docs/api/toolbox/MEMORY_MANAGER.md`).
- The QuickDraw II vector table at $E0/1E00 is corroborated against
  `docs/rom/bank_fd/quickdraw/EQUATES.md` and `FUNCTION_MAP.md` (StdXXX / ShieldCursor entries).
- The GQuit stack at $00/BB00-$00/BCFF is from `docs/api/gsos/GS.OS.md`, and GQuit's Memory Manager
  User ID $3200 (`uGQuit`) is from `docs/api/gsos/Loader/Loader.Equates`.

## Related References

- [GS Battery RAM](<GS Battery RAM.md>) — battery-RAM (BRAM) parameter offsets and the $E1/02C0 mirror.
- [GS Request Codes](<GS Request Codes.md>) — SendRequest / AcceptRequests code map.
- [GS Supervisory Driver IDs](<GS Supervisory Driver IDs.md>) — device-driver identifiers reached through $01/FCA4.
- [GS Analyzer Triggers](<GS Analyzer Triggers.md>) — debug / logic-analyzer trigger addresses.
- [ROM_MEMORY_MAP.md](../rom/ROM_MEMORY_MAP.md) — our in-tree ROM-bank layout tables (banks $FC–$FF).
- [MEMORY_ARCHITECTURE.md](../rom/MEMORY_ARCHITECTURE.md) — the wider memory-architecture write-up.

## Usage Notes

1. **Device-driver development** — reach GS/OS services through the System
   Service vectors at $01/FC00, never through internal kernel addresses; the
   table is the stable, supported interface.
2. **Apple II compatibility code** — the $00/0000-$00/BFFF region preserves the
   legacy Apple II / IIe layout, including the screen holes and I/O hooks at
   their traditional addresses.
3. **Graphics programming** — understand the SHADOW register ($C035) before
   drawing: writes into fast RAM can be set to update the slow-RAM display copy
   automatically, and getting the shadow state wrong is a common cause of a
   blank or torn screen.
4. **Interrupt handlers** — save and restore the MSLOT byte at $07F8; leaving it
   changed corrupts the slot-ROM selection for interrupted code.
5. **Desk accessories** — preserve the Desk Manager and Scheduler state in the
   $E0/1D00 page across entry to and exit from CDA code.

## Technical Notes

- The IIgs uses the 65816's 24-bit addressing across bank-switched 64 KB banks.
- Fast RAM (banks $00-$DF) runs at 2.8 MHz; the Mega II slow-RAM banks
  ($E0-$E1) run at 1 MHz and are what the display hardware scans.
- Shadowing copies writes from the fast-RAM banks into slow RAM so the video
  hardware sees updates without the CPU paying the 1 MHz penalty on every write.
- ROM 03 systems carry 256 KB of ROM; ROM 01 systems carry 128 KB.
- A handful of the entries catalogued here were only valid during specific
  engineering debug sessions; those are retained purely as historical reference
  and are not live addresses on a shipping machine.
</content>
</invoke>
