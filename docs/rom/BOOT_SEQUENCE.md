# Apple IIGS Boot Sequence

**Sources:** `GSFirmware/Monitor/autostart.aii`, `GSFirmware/Monitor/BRAM.INTR071.aii`, `GSFirmware/Monitor/KEYMICRO.CP.RESET.aii`, `GSToolbox/tl/tl.asm`
**Authors:** S. Wozniak (1977), F. Bachman (1985-1987), Joe Bo (1987-1989), Steven Glass (1985-1989)

---

## Overview

The Apple IIGS boot sequence is a carefully orchestrated process that takes the machine from the moment of power-on (or RESET signal) through hardware initialization, ROM validation, system configuration from battery-backed RAM, toolbox initialization, and finally transfer of control to the boot device (disk, network, or ROM).

The sequence spans multiple ROM banks and involves close coordination between:
- **Hardware initialization** (Monitor ROM in Bank $FF)
- **Keyboard microcontroller synchronization** (ADB/GLU communication)
- **Battery RAM configuration** (user preferences)
- **Toolbox initialization** (Tool Locator and ROM tools in Banks $FC-$FE)
- **Boot device selection** (disk, AppleTalk, RAM disk, or scan)

---

## Historical Context

The boot sequence evolved from the original Apple II's simple RESET handler into a sophisticated multi-stage initialization:

| Era | Machine | Boot Complexity |
|-----|---------|-----------------|
| 1977 | Apple II | Simple: clear screen, start BASIC |
| 1979 | Apple II+ | Added Autostart ROM (boot from disk) |
| 1983 | Apple //e | Added 80-column, aux memory support |
| 1986 | Apple IIGS | Full 16-bit native mode, toolbox, ADB |
| 1989 | ROM 03 | Refined boot sequence, improved AppleTalk |

The IIGS boot sequence retains backward compatibility with Apple II software while enabling the full power of the 65816 processor and the GS/OS operating system.

---

## Boot Sequence Phases

```
┌─────────────────────────────────────────────────────────────────────────┐
│                         POWER ON / RESET                                 │
│                              │                                           │
│                              ▼                                           │
│  Phase 1: Hardware Reset ────────────────────────────────────────────   │
│    • CPU fetches RESET vector from $FFFC                                │
│    • Enters emulation mode, interrupts disabled                         │
│    • Jump to RESET routine at $FA62                                     │
│                              │                                           │
│                              ▼                                           │
│  Phase 2: Early Initialization ──────────────────────────────────────   │
│    • Set memory state register (STATEREG)                               │
│    • Initialize video mode                                              │
│    • Call NEWRESET (65816-specific setup)                               │
│    • Check for diagnostic mode (both Apple keys)                        │
│                              │                                           │
│                              ▼                                           │
│  Phase 3: Keyboard Micro Sync ───────────────────────────────────────   │
│    • RESETFDB syncs with ADB microcontroller                            │
│    • Read keyboard button state                                         │
│    • Detect diagnostic/cold start requests                              │
│                              │                                           │
│                              ▼                                           │
│  Phase 4: BATTERYRAM Setup ──────────────────────────────────────────   │
│    • SETUPBR reads/validates battery RAM                                │
│    • Apply user preferences (speed, colors, volume)                     │
│    • Detect warm vs cold start                                          │
│                              │                                           │
│                              ▼                                           │
│  Phase 5: Cold/Warm Boot Decision ───────────────────────────────────   │
│    • Check PWREDUP validation byte                                      │
│    • Cold: clear memory, full initialization                            │
│    • Warm: quick restart through SOFTEV                                 │
│                              │                                           │
│                              ▼                                           │
│  Phase 6: Toolbox Initialization ────────────────────────────────────   │
│    • SpecialInit sets up dispatch vectors                               │
│    • TLBootInit initializes all ROM tools                               │
│    • Memory Manager, QuickDraw, Sound, etc.                             │
│                              │                                           │
│                              ▼                                           │
│  Phase 7: Boot Device Selection ─────────────────────────────────────   │
│    • Read USERSLTST from battery RAM                                    │
│    • Select: slot scan, specific slot, AppleTalk, RAM disk              │
│    • Transfer control to boot device                                    │
│                              │                                           │
│                              ▼                                           │
│  Phase 8: Operating System Load ─────────────────────────────────────   │
│    • ProDOS 8 or GS/OS loaded from boot device                          │
│    • System takes over                                                  │
└─────────────────────────────────────────────────────────────────────────┘
```

---

## Phase 1: Hardware Reset

### CPU State After RESET

When the RESET line is asserted (power-on or hardware reset):

| State | Value | Description |
|-------|-------|-------------|
| Emulation Mode | 1 | CPU starts in 6502 emulation mode |
| D (Direct Page) | $0000 | Direct page at zero page |
| DBR | $00 | Data bank is bank 0 |
| PBR | $00 | Program bank is bank 0 |
| S (Stack) | $01FF | Stack in page 1 (may be random) |
| I flag | 1 | Interrupts disabled |
| D flag | 0 | Decimal mode cleared |
| PC | [$FFFC] | Loaded from RESET vector |

### RESET Vector Fetch

```
$FFFC: $62 $FA  →  PC = $FA62
```

The CPU fetches the 16-bit address from $FFFC-$FFFD and begins execution at $FA62 (the RESET routine).

---

## Phase 2: Early Initialization

### RESET Routine ($FA62)

```asm
RESET:          ; Entry point $FA62
    LDA #$01            ; Enable alternate memory read
    TSB NEWVIDEO        ; Set NEWVIDEO bit 0

    ; Padding to maintain entry point

FBBYTE:         ; $FA68 - compatibility check byte
    LDA #$FB            ; Must be $FB for Apple II compatibility
    SEI                 ; Disable interrupts (safety)
    CLD                 ; Clear decimal mode
    TCS                 ; Initialize stack to $01FF

    JSR NEWRESET        ; 65816-specific initialization

    LDA #$0C            ; Standard memory state
    STA STATEREG        ; Enable ROM, standard mapping

    LDY #9              ; CODE=INIT
    JSR GOTOBANKFF      ; Machine-specific initialization

    LDA CLRROM          ; Deselect any slot ROM
    BIT KBDSTRB         ; Clear keyboard strobe
```

### NEWRESET ($FE36)

```asm
NEWRESET:
    CLC                 ; Prepare for native mode
    XCE                 ; Enter native mode (for JSL)
    JSL >SPELRESET      ; Special power-up reset (65816 setup)
    SEC                 ; Prepare for emulation mode
    XCE                 ; Return to emulation mode

    LDY #$A3            ; Set up BATTERYRAM vectors
    JSR GOTOBANKFF      ; Execute setup code

    ; Continue with video/keyboard setup
    JSR SETNORM         ; Set normal character output
    JSR INIT            ; Initialize video parameters
    JSR SETVID          ; Set video as output device
    BRA SETKBD          ; Set keyboard as input device
```

### 80-Column Detection

```asm
    JSR T480CARD        ; Check 80-column preference
    BNE @1              ; Skip if 40-column mode
    JSR TSTFORCUR4      ; Switch to 80-column mode
@1:
    JSR DONEWBELL2      ; Beep (also delays for key debounce)
```

---

## Phase 3: Keyboard Microcontroller Synchronization

### RESETFDB - ADB Microcontroller Reset

The Apple IIGS uses a dedicated microcontroller for keyboard, mouse, and ADB management. During boot, the Monitor must synchronize with this microcontroller.

```asm
RESETFDB:               ; Entry point for RESET
    REP #$10            ; 16-bit X/Y
    LDX #6000           ; Timeout ~30ms
@1:
    DEX                 ; Clear data register until ready
    BEQ @2              ; Timeout reached
    LDA |DATAREG        ; Read and ignore pending data
    LDA |KMSTATUS       ; Check status
    ROR A               ; Data register full bit to carry
    BCS @1              ; Loop while data pending
@2:
    LDA #$07            ; SYNCH command
    JSR CMDSEND         ; Send to microcontroller
    LDA |DATAREG        ; Clear any response

    JSR SETUPMODE       ; Send keyboard mode byte
    JSR SETUPCNFG       ; Send configuration bytes
    JSR SETKBDMSE       ; Set keyboard/mouse parameters
    JSR SETDISKEJ       ; Set disk eject key options
```

### Diagnostic Mode Detection

```asm
    LDA #$FF            ; Long delay (~162ms)
    JSR WAIT            ; Wait for micro to stabilize

    LDA BUTN0           ; Read Open Apple key
    STA |EXTENDBNK      ; Save for later
    ROL A               ; Shift to carry
    LDA BUTN1           ; Read Solid Apple key
    STA |EXTENDBNK+1    ; Save for later
    BPL @6              ; If either button up, skip diags
    BCC @6              ; If either button up, skip diags

@5: ; Both Apple keys pressed
    SEP #$30            ; 8-bit mode
    JSR RAMVCTRS2       ; Set up Bank $E1 vectors
    JMP >DIAGS          ; Enter diagnostic mode
```

---

## Phase 4: BATTERYRAM Setup

### SETUPBR - Read and Apply User Preferences

```asm
SETUPBR:
    ; Initialize SCC oscillator
    LDA #11             ; Register 11
    STA SCCAREG         ; Select register
    LDA #$D2            ; Enable oscillator
    STA SCCAREG         ; Write value

    JSR RESETFF         ; Reset some firmware state
    JSL >READBR         ; Read BATTERYRAM to buffer

    PHB                 ; Save data bank
    JSR DBTOE1          ; Switch to bank $E1

    ; Set up AppleTalk boot configuration
    STZ |APTALKPORT     ; 0=NONE, 1=PORT1, 2=PORT2
    STZ |APTALKBOOT     ; 0=NONE, 1=$C100, 2=$C200
    STZ |APTALKRPMM     ; Remote printing flag

    ; Check slot 2 for AppleTalk
    LDA |USERSLT2       ; User's slot 2 preference
    CMP #$02            ; 0=Printer, 1=Modem, 2=AppleTalk
    BEQ @2              ; Set for slot 2 AppleTalk

@1: ; Check slot 1 for AppleTalk
    LDA |SPCLSLT1       ; Slot 1 preference
    CMP #$02            ; AppleTalk?
    BNE @3              ; Not AppleTalk
    DEC A               ; Make it 1
@2:
    STA |APTALKPORT     ; Store port selection
    STA |APTALKBOOT     ; Store boot preference
    STA |APTALKRPMM     ; Store remote printing
```

### SETUPBR2 - Apply User Preferences

```asm
SETUPBR2:
    JSL >READBR         ; Read BATTERYRAM
    PHB
    JSR DBTOE1          ; Bank $E1

    STZ |ORGMEMORY      ; Zero for monitor commands

    ; System speed
    CLC                 ; Clear carry
    LDA |USERSPEED      ; User's speed preference
    ROR A               ; Shift to bit 7
    ROR A               ; Bit7=1 fast, Bit7=0 slow
    STA |SYSTEMSPD      ; Store system speed

    ; Colors
    JSR SETCOLORS       ; Apply color preferences

    ; Volume
    LDA SOUNDCTL        ; Get current sound control
    AND #$F0            ; Keep high nibble
    ORA |USERVOL        ; Add user volume (0-15)
    STA SOUNDCTL        ; Apply volume

    ; Also set IRQ volume
    LDA |USERVOL
    STA |IRQ_VOLUME
    ASL A               ; Shift to high nibble
    ASL A
    ASL A
    ASL A
    STA |SYSVOLLOC      ; For Ensoniq routines

    JSR FIXCURSHIFTER   ; Set cursor flash rate
    JSR |PANELFDB       ; Set up ADB parameters

    PLB                 ; Restore data bank
    RTS
```

---

## Phase 5: Cold vs Warm Boot Decision

### The "Funny Complement" Check

The Apple IIGS uses a clever validation scheme to detect warm vs cold starts:

```asm
    LDA SOFTEV+1        ; Get soft entry vector high byte
    EOR #$A5            ; XOR with magic value
    CMP PWREDUP         ; Compare with power-up byte
    BNE PWRUP           ; Not equal = cold start (power loss)

    ; If equal, it's a warm start
    LDA SOFTEV          ; Additional check
    BNE NOFIX           ; Non-zero = warm start confirmed

    ; Check if pointing at BASIC
    LDA #$E0
    CMP SOFTEV+1
    BNE NOFIX           ; Not BASIC = warm start

    ; Pointing at BASIC during cold start - need full init
    LDY #3
    JMP NEWFIXSEV       ; Do cold start
```

### Validation Mechanism

| Memory Location | Purpose |
|-----------------|---------|
| SOFTEV ($03F2-$03F3) | Warm start entry vector |
| PWREDUP ($03F4) | Power-up validation byte |

**Formula:** `PWREDUP = SOFTEV+1 XOR $A5`

If power is lost, RAM contents become random and this relationship breaks, triggering a cold start.

---

## Phase 5a: Cold Start (PWRUP)

```asm
PWRUP:                  ; Power-up cold start
    JSR NEWRESET2       ; Clear memory, show Apple IIgs message

    ; Set up page 3 vectors
    LDX #5              ; 5 bytes to copy
@1:
    LDA PWRCON-1,X      ; Get default vector bytes
    STA BRKV-1,X        ; Store in page 3 ($03F0)
    DEX
    BNE @1

    BRA WHO2BOOT        ; Determine boot device

NEWRESET2:
    JSR SETMEMORY00     ; Clear RAM (pattern fill)
    JSR HOME            ; Clear screen
    LDY #$A4            ; Message index
    JSR GOTOBANKFF      ; Print "Apple IIgs" message
    LDY #$9D            ; More coldstart work
    JSR GOTOBANKFF
    JSR ENBDATAREG      ; Enable ADB interrupts

    ; Check for Control Panel request
    LDA >EXTENDBNK+1    ; Solid Apple button state
    BMI SHOWCP          ; If down, show control panel
    RTS
```

### Memory Initialization (SETMEMORY00)

```asm
SETMEMORY00:
    STZ $800            ; Pattern to fill with (0)
    CLC
    XCE                 ; Native mode
    REP #$30            ; 16-bit
    LDX #$800           ; Starting address
    TXY                 ; Destination = start + 1
    INY
    LDA #$B7FE          ; Number of bytes to move
    MVN 0,0             ; Block move (fills with 0)
    BRA MAINSIDE        ; Return to emulation mode
```

---

## Phase 5b: Warm Start (NOFIX)

```asm
NOFIX:
    JSR WARMUPAPTALK    ; Warm-start AppleTalk, enable interrupts
    JMP (SOFTEV)        ; Continue through soft entry vector

WARMUPAPTALK:
    CLC                 ; Native mode
    XCE
    PHP                 ; Save status
    JSL >APTALKRESET    ; Warm-start AppleTalk
    PLP                 ; Restore status
    XCE                 ; Back to emulation

ENBDATAREG:
    SEI                 ; Disable interrupts briefly
    LDA #$10            ; Enable data register interrupt
    TSB KMSTATUS        ; Via key GLU
    CLI                 ; Re-enable interrupts
```

---

## Phase 6: Toolbox Initialization

### SpecialInit - Dispatch Vector Setup

Called by NEWRESET in native 8-bit mode:

```asm
SpecialInit:
    REP #$30            ; 16-bit A and X/Y

    ; Install jump table at $E10000
    LDX #14
OtherLoop:
    LDA >JumpTable,X
    STA >RealDispatch,X
    DEX
    DEX
    BPL OtherLoop

    ; Set TPT pointer to ROM table
    LDA #ROM_TPT
    STA >TPTPtr
    LDA #^ROM_TPT
    STA >TPTPtr+2
    STA >WAPTPtr+2      ; High word prevents accidental access

    ; Set user TPT to dummy table
    LDA #UserDummyTable
    STA >U_TPTPtr
    LDA #^UserDummyTable
    STA >U_TPTPtr+2

    ; Install strip vectors
    LDX #6
LastLoop:
    LDA >EndCallVector,X
    STA >ToBusyStrip,X
    DEX
    DEX
    BPL LastLoop

    ; Set toolbox patcher vector
    LDA >ToToolboxPatcher
    STA >LLToolboxVector
    LDA >ToToolboxPatcher+2
    STA >LLToolboxVector+2

    JSL FixOSStackEntry

    ; Initialize all tools
    LDX #$0101          ; TLBootInit
    JSL RealDispatch
    BCS SomethingsWrong

    JSL RomToolHook     ; Install ROM tools from other banks
    CLC

SomethingsWrong:
    SEP #$30            ; 8-bit for return to Fern
    RTL

JumpTable:
    JML Dispatch        ; $E10000 - System dispatch
    JML GluDispatch     ; $E10004 - Glue dispatch
    JML U_Dispatch      ; $E10008 - User dispatch
    JML U_GluDispatch   ; $E1000C - User glue dispatch
```

### TLBootInit - Tool Locator Boot Initialization

```asm
BootInit:               ; $0101 call
    ; Get stack space
    TSC
    SEC
    SBC #ZPSize-1
    TCS
    PHD
    TCD

    ; Initialize Memory Manager
    LDX #$0102          ; MMBootInit
    JSL $E10000
    BCC cont1
    JMP Die             ; Memory manager failed

cont1:
    JSL MMWarmStart1    ; Memory manager warm start vector

    ; Calculate WAPT size from ROM TPT count
    LDA >TPTPtr
    STA TPTRef
    LDA >TPTPtr+2
    STA TPTRef+2

    LDA [TPTRef]        ; Get tool count
    ASL A               ; * 4 for WAPT size
    ASL A

    JSR TLNewHandle     ; Allocate WAPT
    BCC cont2
    BRL Die

cont2:
    STA WAPTRef
    STX WAPTRef+2

    ; Dereference and store WAPT pointer
    LDA [WAPTRef]
    TAX
    LDY #2
    LDA [WAPTRef],Y
    STA WAPTRef+2
    STA >WAPTPtr+2
    STX WAPTRef
    TXA
    STA >WAPTPtr

    ; Zero the WAPT
    LDA [TPTRef]
    ASL A
    ASL A
    TAY
    DEY
    DEY
    LDA #0
ZeroLoop:
    STA [WAPTRef],Y
    DEY
    DEY
    BPL ZeroLoop

    ; Set up user WAPT
    JSR SetUpUserWAPT
    BCS Die

    ; Initialize each ROM tool starting with #3
    PEA $0103           ; First tool to init
InitLoop:
    LDA 1,S             ; Get tool number
    TAX
    JSL $E10000         ; Call BootInit for this tool
    BCS CheckError
KeepGoing:
    LDA 1,S
    INC A               ; Next tool
    STA 1,S
    BRA InitLoop

CheckError:
    CMP #BadFuncNum     ; Tool exists but no BootInit?
    BEQ KeepGoing       ; That's OK, continue

    LDX #0              ; Assume no error
    CMP #BadTSNum       ; Reached end of TPT?
    BEQ NoError         ; Done!

    TAX                 ; Real error occurred
NoError:
    PLA                 ; Clean stack

Die:
    PLD                 ; Restore direct page
    TSC                 ; Fix stack
    CLC
    ADC #ZPSize+ParamSize-1
    TCS
    TXA                 ; Error code to A
    CMP #1              ; Set carry if error
    BCS NeverMind

    JSL MMWarmStart2    ; Cannot return error here

    ; Set default TPT
    LDA #0
    STA >DefaultTPTPtr
    STA >DefaultTPTPtr+2
    _SetDefaultTPT
    CLC

NeverMind:
    RTL
```

### ROM Tool Pointer Table (ROM_TPT)

The ROM contains a pre-built TPT with pointers to all built-in tools:

```
ROM_TPT:
    DC.L (TheEnd-ROM_TPT)/4  ; Tool count + 1
    DC.L TLTable             ; 1  Tool Locator
    DC.L MMCallTable         ; 2  Memory Manager
    DC.L MTCallTable         ; 3  Misc Tools
    DC.L CallTable           ; 4  QuickDraw
    DC.L DACallTable         ; 5  Desk Accessory Manager
    DC.L EMCallTable         ; 6  Event Manager
    DC.L SchedulerCallTable  ; 7  Scheduler
    DC.L SoundCallTable      ; 8  Sound Manager
    DC.L SKIFNCTBL           ; 9  ADB Tool (FDB)
    DC.L SaneCallTable       ; 10 SANE
    DC.L IMCallTable         ; 11 Integer Math
    DC.L TextCallTable       ; 12 Text Tools
    DC.L RDCallTable         ; 13 RAM Disk
    DC.L WindowCallTable     ; 14 Window Manager
    DC.L MenuCallTable       ; 15 Menu Manager
    DC.L ControlCallTable    ; 16 Control Manager
    DC.L DummyTable          ; 17 Loader (disk only)
    DC.L DummyTable          ; 18 QDAux (disk only)
    DC.L DummyTable          ; 19 Print Manager
    DC.L LECallTable         ; 20 LineEdit
    DC.L DialogCallTable     ; 21 Dialog Manager
    DC.L ScrapCallTable      ; 22 Scrap Manager
    DC.L DummyTable          ; 23 Standard File
    ; ... continues through tool 48
```

### Tool Initialization Order

| Order | Tool # | Tool Name | Notes |
|-------|--------|-----------|-------|
| 1 | $01 | Tool Locator | Self-initializes, sets up WAPT |
| 2 | $02 | Memory Manager | Required by all other tools |
| 3 | $03 | Misc Tools | Utility functions |
| 4 | $04 | QuickDraw | Graphics system |
| 5 | $05 | Desk Accessory Manager | NDA/CDA support |
| 6 | $06 | Event Manager | Input handling |
| 7 | $07 | Scheduler | Task scheduling |
| 8 | $08 | Sound Manager | Audio system |
| 9 | $09 | ADB Tool | Keyboard/mouse |
| 10 | $0A | SANE | Floating point |
| 11 | $0B | Integer Math | Integer arithmetic |
| 12 | $0C | Text Tools | Character handling |
| 13 | $0D | RAM Disk | RAM disk support |
| 14+ | ... | Others | Remaining ROM tools |

---

## Phase 7: Boot Device Selection

### WHO2BOOT - Determine Boot Device

```asm
WHO2BOOT:
    LDA >USERSLTST      ; User's startup slot preference
    BEQ SCAN2BOOT       ; 0 = scan all slots
    CMP #$8             ; 8=RAMdisk, 9=ROMdisk, A=AppleTalk
    BCC WHO2BOOT2       ; <8 = specific slot
    BRA MAYBEAPTALK     ; >=8 = special boot

BOOTSMART:
    LDA #$5             ; SmartPort slot
WHO2BOOT2:
    ORA #$C0            ; Make high byte of $Cn00
    INC A               ; Offset for scan routine
    BRA SETPLP2

SCAN2BOOT:
    LDA #$C8            ; Start at slot 7+1
    BRA SETPLP2

MAYBEAPTALK:
    CMP #$0A            ; AppleTalk boot?
    BNE BOOTSMART       ; No, boot SmartPort
    JMP TRYAPTALK       ; Try AppleTalk
```

### Slot Scanning (SLOOP)

```asm
SETPLP2:
    STA LOC1            ; High byte of slot pointer
    STZ LOC0            ; Low byte = 0

SLOOP:
    LDY #5              ; Check bytes at offset 1, 3, 5
    DEC LOC1            ; Next lower slot
    LDA #0              ; Must have 0 at $FABF
    LDA LOC1
    CMP #$C0            ; Below slot 0?
    BEQ NODISK          ; Yes, no bootable disk found
    STA MSLOT           ; Save current slot

@1:
    LDA (LOC0),Y        ; Read slot ID byte
    CMP DISKID-1,Y      ; Compare to disk signature
    BNE SLOOP           ; Not a disk, try next slot
    DEY
    DEY
    BPL @1              ; Check all 3 bytes

    JMP (LOC0)          ; Boot from this slot!

DISKID:
    DC.B $20,$FF,$00,$FF ; Disk II identification bytes
    DC.B $03,$FF,$3C
```

### AppleTalk Boot

```asm
TRYAPTALK:
    LDA >APTALKBOOT     ; Check AppleTalk boot byte
    BEQ @2              ; 0 = none selected
    CMP #$02            ; Slot 2?
    BNE @1              ; No, try slot 1
    JMP BOOTAPTALK2     ; Boot via slot 2
@1:
    JMP BOOTAPTALK1     ; Boot via slot 1
@2:
    JMP NODISK          ; No AppleTalk, show error
```

### Boot Failure

```asm
NODISK:
    LDY #$98            ; Message: "Check Startup Device"
    JMP GOTOBANKFF      ; Display message and halt
```

---

## Phase 8: Control Transfer

Once a bootable device is found, control transfers to the boot block at $800:

```
1. Slot ROM at $Cn00 executed
2. Block 0 loaded to $800
3. JMP $801 (or $800 depending on format)
4. Boot block loads operating system
5. GS/OS or ProDOS 8 takes control
```

---

## Special Boot Modes

### Diagnostic Mode

**Trigger:** Hold both Apple keys during boot

```asm
    LDA BUTN0           ; Open Apple
    STA |EXTENDBNK
    ROL A
    LDA BUTN1           ; Solid Apple
    STA |EXTENDBNK+1
    BPL @6              ; Either up = skip diags
    BCC @6

    ; Both down - enter diagnostics
    JSR RAMVCTRS2
    JMP >DIAGS
```

### Control Panel Mode

**Trigger:** Hold Solid Apple during boot (after both-key check)

```asm
SHOWCP:
    LDA >GSC            ; Check test jumper
    ASL A               ; Bit 6 to carry
    BMI JUMPERON        ; Test jumper set, skip

    CLC
    XCE                 ; Native mode
    JSL >SPEC_PANEL     ; Enter Control Panel
    SEC
    XCE                 ; Emulation mode
    JMP RESET           ; Restart boot sequence
```

### Force Cold Start

**Trigger:** Both Apple keys + Shift during boot

```asm
    LDA |EXTENDBNK      ; Both Apple keys?
    ORA |EXTENDBNK+1
    BPL @7              ; No, continue

    LDA #$00            ; Force cold start
    STA >PWREDUP        ; Clear validation
    STA >SOFTEV+1       ; Clear soft entry

    LDA |KEYMODREG      ; Check Shift key
    ROR A               ; Bit 0 to carry
    BCC @7              ; Not held

    STZ |RAMDSKPWRUP    ; Force RAM disk init too
```

---

## Bank $E1 Dispatch Vectors

The following vectors are set up during SpecialInit:

| Address | Name | Target |
|---------|------|--------|
| $E10000 | DISPATCH1 | System tool dispatch |
| $E10004 | DISPATCH2 | Glue dispatch |
| $E10008 | UDISPATCH1 | User tool dispatch |
| $E1000C | UDISPATCH2 | User glue dispatch |
| $E10010 | INTMGRV | Interrupt manager |

---

## Timing Considerations

| Phase | Approximate Time | Notes |
|-------|-----------------|-------|
| Hardware reset | <1ms | CPU initialization |
| Early init | ~10ms | Memory state setup |
| Micro sync | ~200ms | ADB microcontroller |
| BATTERYRAM | ~50ms | Read and apply |
| Memory clear | ~500ms | Cold start only |
| Tool init | ~100ms | Varies by tools |
| Boot device | Variable | Depends on device |

**Total cold boot:** ~1-2 seconds to boot block
**Total warm boot:** ~300ms to SOFTEV

---

## Error Handling

### System Death Conditions

- Memory Manager fails to initialize
- Tool initialization returns fatal error
- No bootable device found (displays message)

### Recovery

- Most errors during boot result in "Check Startup Device" message
- User can enter Control Panel to change settings
- Diagnostic mode available for hardware testing

---

## Related Documentation

- [CPU Vectors](bank_ff/components/cpu_vectors/CPU_VECTORS.md) - RESET vector and interrupt handling
- [Tool Locator](bank_fe/tool_locator/TOOL_LOCATOR.md) - Dispatch mechanism details
- [Memory Manager](bank_fc/memory_manager/MEMORY_MANAGER.md) - Heap initialization
- [Common Routines](bank_fe/common_routines/COMMON_ROUTINES.md) - Strip routines used during init
