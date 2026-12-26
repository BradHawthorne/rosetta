# mainline.aii -- AD3.5 Driver Main Entry and Command Dispatch

| Property | Value |
|----------|-------|
| Component | mainline.aii -- AD3.5 Driver Main Entry and Command Dispatch |
| Location | Bank $FF |
| Address Range | $FF3400 - $FF55FF |
| Size | 8,704 bytes |


## Purpose

This file implements the primary entry point, initialization, command dispatch, block I/O
(read/write), and the GCR nibble encoding/decoding tables for the Apple IIgs 3.5" floppy
disk driver. It resides at `$FF3400` in ROM and is invoked by the SmartPort firmware
whenever a command targets a 3.5" drive unit.

The module handles:
- Cold start initialization (first invocation after power-on)
- Warm start mid-eject recovery
- SmartPort command validation and dispatch (13 commands)
- Status reporting (device info, block count, error counters)
- Block-level read/write with retry state machine
- Direct-read buffer qualification (FastBufr)
- Nibble encoding tables (NIBTAB, DNIBTAB) for GCR data conversion

---

## Entry Point Flow

```
SmartPort Firmware
       |
       v
+------------------+
| DSONY_ENTRY      |  X = unit number from SmartPort
+------------------+
       |
       | JSR regs_setup    (set DBR=$E1, assert /ENBL3.5, save X)
       | STZ mac_flag      (clear MacRead/MacWrite marker)
       |
       v
+------------------+     $A5 != power1?
| Cold Start Check |--------------------+
| CMP power1       |                    |
+------------------+                    v
       | ($A5 == power1)       +------------------+
       |                       | COLD START INIT  |
       v                       |  InitFormat      |
+------------------+           |  InitHooks       |
| WARMSTART        |           |  initmarks       |
| (mid-eject chk)  |           |  configure       |
+------------------+           +------------------+
       |                                |
       v                                v
+------------------+
| MAINLINE         |  <-- top-level command loop
|  JSR vector      |
|  ISM cleanup     |
|  BIT DeSelect    |
|  STZ diskreg     |
|  return C/A      |
+------------------+
```

---

## Cold Start Initialization Sequence

On the first invocation after power-on (detected by `power1 != $A5`):

| Step | Routine | Purpose |
|------|---------|---------|
| 1 | `InitFormat` | Set interleave=4, sides=$80 (double), clear FmtOption |
| 2 | `InitHooks` | Copy ROM hook table (8 hook pairs) to RAM at `$E1/0F6D` |
| 3 | `initmarks` | Copy ROM mark table (20 bytes) to RAM mark area |
| 4 | `configure` | Probe drives, assign unit IDs, eject blanks |

After initialization, the `power1` sentinel is set to `$A5` so subsequent calls
skip directly to warm start.

---

## Nibble Encoding Tables

### DNIBTAB -- Denibblize Table (Disk Byte to Data)

Converts 7-bit GCR disk bytes (range `$96`-`$FF`) to 6-bit data values (0-63).

```
Disk Byte    Valid?    Data Value
--------     ------    ----------
$96          Yes       $00
$97          Yes       $01
$98          NO        ($98 = self-flag)
$99          NO        ($99 = self-flag)
$9A          Yes       $02
$9B          Yes       $03
...
$FE          Yes       $3E
$FF          Yes       $3F
```

**Alignment requirement**: The table must end at a page boundary so that
`DNIBTAB-$96` is page-aligned. Read loops index with `LDA DNIBTAB-$96,X` where
X is the raw disk byte, avoiding page-crossing penalties in timing-critical code.

Invalid entries contain their own byte value (>= $80), which the read routine
detects as an error since valid decoded data is always 0-63.

### NIBTAB -- Nibblize Table (Data to Disk Byte)

The inverse of DNIBTAB: maps 6-bit values (0-63) to valid GCR disk bytes.

```
Data Value    Disk Byte
----------    ---------
$00           $96
$01           $97
$02           $9A
$03           $9B
...
$3E           $FE
$3F           $FF
```

**Four identical copies** are stored consecutively (256 bytes total). This is a
write-loop optimization: the nibblize routine processes BUF1, BUF2, and BUF3
with different base addresses. Having 4 copies ensures any index 0-63 plus any
base offset lands in a valid table copy, eliminating index masking.

---

## Command Dispatch Flow

```
VECTOR
  |
  JMP VectorHook -------> Hook #7 (patchable, default: Vector+4)
  |
  v
+---------------------------+
| Unit Number Resolution    |
| Search UNITID[0..1] for   |
| matching SmartPort unit   |
+---------------------------+
  | found              | not found
  v                    v
  STX drive          LDA #$11 (bad unit)
  |                  STA statbyte; RTS
  v
+---------------------------+
| Clear Status Area         |
| (skip if cmdcode == 0)    |
+---------------------------+
  |
  v
+---------------------------+
| Validate Command Code     |
| CMP #NCOMMANDS (13)       |
+---------------------------+
  | valid              | invalid
  v                    v
  |                  LDA #cmderror; BRL set_err
  v
+---------------------------+
| Validate Parameter Count  |
| CMP PARMCTAB[cmdcode]     |
+---------------------------+
  | match              | mismatch
  v                    v
  ASL; TAX           LDA #PCountErr; BRL set_err
  JMP (FNTABLE,X)
```

### FNTABLE -- Command Dispatch Table

| Code | Command | Handler | Parms | Direction |
|------|---------|---------|-------|-----------|
| 0 | Status | `STATUS` | 3 | Read |
| 1 | Read | `READBLK` | 3 | Read |
| 2 | Write | `WRITEBLK` | 3 | Write |
| 3 | Format | `FORMATVOL` | 1 | Read |
| 4 | Control | `CONTROL` | 3 | Write |
| 5 | Init | `INITCMD` | 2 | Read |
| 6 | Open | `ILLCMDCODE` | -- | (not supported) |
| 7 | Close | `ILLCMDCODE` | -- | (not supported) |
| 8 | MacRead | `MACREAD` | 4 | Write |
| 9 | MacWrite | `MACWRITE` | 4 | Write |
| 10 | SetFmtOpt | `SETFMTOPT` | 3 | Read |
| 11 | GetFmtOpt | `GETFMTOPT` | 3 | Read |
| 12 | RawRead | `RAWREAD` | 4 | Read |

---

## Status Call Hierarchy

```
STATUS
  |
  +-- CMP #nscodes (boundary check)
  |
  +-- ASL; TAX; push SCTABLE[x]; RTS (dispatch)
       |
       +-- Code $00: BASICSTAT
       |     |-- EnblnSens (enable drive, read DIP/DSW/WRPROT)
       |     |-- Construct status byte ($E8 | online | wrprot | dsw)
       |     |-- Volume type determination
       |     |     |-- Offline? -> OfflineX, ClearDSW, return 0 blocks
       |     |     |-- DSW? -> UnkVolx, ClearDSW, MountVol
       |     |     |-- Known type -> lookup VOLSIZETBL
       |     |-- Return block count (2 or 3 bytes)
       |     +-- STAT_EXIT
       |
       +-- Code $03: STATDIB
       |     |-- JSR BasicStat (first 4 bytes)
       |     |-- Copy DIBString: "DISK 3.5" + type/subtype/version
       |     |-- If ext_flag: set SuperCmds bit
       |     +-- RTS
       |
       +-- Code $05: STATDEV
       |     |-- Copy STATUSTAB[0..6] to user buffer
       |     +-- STAT_EXIT
       |
       +-- Code $06: GET_VARS (dump driver variables)
       +-- Code $07: GET_BUFF_ADDR (dump buffer addresses)
       +-- Codes $01,$02,$04: ILLCODE ($21 error)
```

### Volume Size Table

| Type Code | Format | Block Count | Capacity |
|-----------|--------|-------------|----------|
| 0 | Unknown | 0 | -- |
| 2 | 400K GCR (SS) | 800 | 400 KB |
| 4 | 800K GCR 4:1 (DS) | 1600 | 800 KB |
| 6 | 1440K MFM (HD) | 2880 | 1440 KB |
| 8 | 720K MFM (DD) | 1440 | 720 KB |
| $A | 1440K MFM 2:1 | 2880 | 1440 KB |
| $C | 800K GCR 2:1 | 1600 | 800 KB |

---

## ReadBlk / WriteBlk Retry State Machine

```
                   +------------------+
                   | READBLK/WRITEBLK |
                   +------------------+
                          |
                 SensnChk (DIP/DSW/WRPROT)
                          |
                   blockchk (validate block#)
                          |
                   ISM setup (if MFM volume)
                          |
                   blkmap (block -> cyl/side/sect)
                          |
                   FastBufr (read only: check fast RAM)
                          |
                   seekret = MAXSEEKS (4)
                   readret = MAXRET (150)
                          |
                   MotorOn (spin up drive)
                          |
              +-----------v-----------+
              |       MORESEEK        |<---------+
              +-----------------------+          |
                    |                            |
         seekret == SKRCLTHRSH(2)?               |
               yes/    \no                       |
              v         v                        |
         ARECAL      ASEEK                       |
         (recal)     (seek to cyl)               |
              \       /                          |
               v     v                           |
              seek ok?                           |
             yes/  \no                           |
            v       v                            |
            |    OOPSEEK                         |
            |    DEC seekret                     |
            |    seekret==0? ---> RDWRERR ($27)  |
            |        |                           |
            |        +---------------------------+
            v
     +------v-------+
     |  GRABHEADR   |<-----------+
     |  JSR rdaddr  |            |
     +--------------+            |
        ok?  |  \err             |
             |   |               |
             |   +-- timeout? ---+-- (double retry)
             |   +-- offline? ---> goseterr
             |   +-- cs/bs? -----> TRYMORE
             v                         |
     cylinder match?                   |
        yes/  \no                      |
       v       v                       |
       |    update curcyl              |
       |    flag sftskerror            |
       |    goto oopseek               |
       v                               |
     side match?                       |
        yes/  \no ------> TRYMORE     |
       v                       |       |
     sector match?             |       |
        yes/  \no ------> TRYMORE     |
       v                       |       |
  +----v----+                  |       |
  | DO I/O  |                  |       |
  +---------+                  |       |
  Read:                        |       |
    JSR ReadData               |       |
    err? ----------------------+       |
    DRswtch? skip MergeIt              |
    JSR MergeIt                        |
    check error2 -> SoftError          |
  Write:                               |
    JSR WriteData                      |
    RTS                                |
                                       |
  TRYMORE:                             |
    INC retry (visible counter)        |
    DEC readret                        |
    readret==0? ---> RDWRERR ($27)     |
    readret==RCLTHRESH(75)? -> ARECAL  |
    else goto GRABHEADR ---------------+
```

### Retry Constants

| Constant | Value | Purpose |
|----------|-------|---------|
| MAXSEEKS | 4 | Maximum seek retries before fatal |
| MAXRET | 150 | Maximum sector-level retries |
| RCLTHRESH | 75 | Retry count at which recalibrate is performed |
| SKRCLTHRSH | 2 | Seek count at which recalibrate precedes seek |

---

## FastBufr Decision Tree

Determines whether the user buffer qualifies for DirectRead (bypassing
intermediate BUF1/BUF2/BUF3 buffers).

```
FastBufr
  |
  DRswtch = $00 (assume slow)
  |
  MFM volume? ---------> FAST (MFM always uses direct path)
  |
  MacRead (524 bytes)? -> SLOW (tag bytes need special handling)
  |
  Bank = $E0 or $E1? ---> SLOW (I/O space, driver variables)
  |
  Bank >= $02?
    yes: page == $FF? --> SLOW (bank boundary)
         else ---------> FAST
    no: (bank 0 or 1)
        |
        SHADOW & $1E == $1E? -> FAST (all shadow inhibited)
        |
        Check start page:
          chkpgslow(cmdbuffl+1) -> SLOW if shadowed
        Check end page:
          chkpgslow(cmdbuffl+1 + 2) -> SLOW if shadowed
        |
        Both fast -> FAST

  FAST: DRswtch = $FF
  SLOW: DRswtch = $00
```

### chkpgslow Page Classification (Banks 0/1)

```
Page Range     Status           Condition
---------      ------           ---------
$00-$0B        Always SLOW      Zero page, stack, system area
$0C-$1F        Always FAST      Free RAM
$20-$3F        Conditional      Hi-Res 1: SHADOW bit 1 inhibits
                                Bank 1: also check bit 4 (aux)
$40-$5F        Conditional      Hi-Res 2: SHADOW bit 2 inhibits
                                Bank 1: also check bit 4 (aux)
$60-$9F        Conditional      Super Hi-Res (bank 1 only):
               (bank 1)         SHADOW bit 3 inhibits
$A0-$BF        Always FAST      No display mapping
$C0-$CF        Always SLOW      I/O space
$D0-$FE        Always FAST      High RAM
$FF            Always SLOW      Bank boundary risk
```

---

## Volume Mounting and Type Detection Flow

```
BasicStat
  |
  EnblnSens -> V=offline, N=dsw
  |
  Offline (V=1)?
    |-- OfflineX: clear volsts to offline/unknown
    |-- ClearDSW
    +-- Return 0 blocks
  |
  DSW (N=1)?
    |-- UnkVolx: mark voltype unknown
    |-- ClearDSW
    +-- Fall through to mount check
  |
  volsts & $1F == 0? (type unknown)
    |-- JSR MountVol
    |    |-- Read track 0 address field
    |    |-- Determine format from:
    |    |     Format byte -> GCR single/double
    |    |     ISM response -> MFM 720K/1440K
    |    +-- Set volsts type code
    |
  Lookup VOLSIZETBL[voltype] -> block count
  Store to user buffer
```

---

## Hook Table Structure

The hook table at `$E1/0F6D` contains 8 patchable operation vectors:

```
Offset  Hook#  Operation           Default Target
------  -----  ---------           --------------
+2      0      RdAddr_GCR          Read GCR address field
+8      1      ReadData_GCR        Read GCR data field
+14     2      WriteData_GCR       Write GCR data field
+20     3      Seek+4              Seek to cylinder
+26     4      Format_Vol          Format entire volume
+32     5      WriteTrk_GCR        Write complete GCR track
+38     6      Verify_GCR          Verify GCR track
+44     7      Vector+4            Command dispatch

Each entry: [JMP active] [JMP default] = 6 bytes
Total: 2 (length word) + 48 (8 * 6) = 50 bytes
```

Copy-protection or diagnostic patches modify the "active" JMP address while
preserving the "default" JMP as a reset target.

---

## Mark Table Structure

The mark table (20 bytes at RAM `MarkTab`) defines GCR field delimiters:

```
Offset  Value(s)       Purpose
------  --------       -------
[0]     $FF            Data sector nibble identifier
[1-4]   $AD,$AA,$D5,$FF  Data field prologue (reversed: D5 AA AD)
[5-9]   $FC,$F3,$CF,$3F,$FF  Sync field (10-bit self-sync pattern)
[10]    $FF            Padding
[11]    $AA            Bitslip mark 2 (field epilogue)
[12]    $DE            Bitslip mark 1 (field epilogue)
[13-17] $FF x5         Address field info placeholder
[18-21] $96,$AA,$D5,$FF  Address prologue (reversed: D5 AA 96)
```

Marks are stored reversed because the read routine compares backward
(decrementing X from 2 to 0).

---

## Key Routines

| Routine | Entry Conditions | Outputs | Notes |
|---------|-----------------|---------|-------|
| `DSONY_ENTRY` | X=unit number, ZP $42+ loaded | C=err, A=status | Main entry from SmartPort |
| `VECTOR` | cmdcode, cmdUnit in ZP | Dispatches to handler | Validates cmd + pcount |
| `READBLK` | block#, buffer ptr in ZP | Data in user buffer | 150 retries, 4 reseeks |
| `WRITEBLK` | block#, buffer ptr, data | Data written to disk | WritePrep splits to BUF1/2/3 |
| `BASICSTAT` | drive selected | Status + blocks in buffer | Handles mount/unmount |
| `STATDIB` | drive selected | DIB in user buffer | "DISK 3.5" + type info |
| `STATDEV` | drive selected | STATUSTAB in buffer | Error counters |
| `FastBufr` | cmdbuffl set | DRswtch = $00 or $FF | Checks shadow, bank, page |
| `InitFormat` | (cold start) | Interleave=4, sides=$80 | Default format params |
| `InitHooks` | (cold start) | Hooks[] = ROM defaults | 8 hook vectors |
| `initmarks` | (cold start) | MarkTab = ROM defaults | GCR field markers |

---

## Cross-References

| File | Relationship |
|------|-------------|
| `read.aii` | GCR/MFM read routines called by READBLK |
| `write.aii` | GCR/MFM write routines called by WRITEBLK |
| `subroutines.aii` | EnblnSens, MotorOn, Seek, recal, blkmap, MergeIt, configure |
| `equates.aii` | All constants, hardware addresses, error codes, variable layout |
| `AD35driver.aii` | Master include file that assembles the complete driver |