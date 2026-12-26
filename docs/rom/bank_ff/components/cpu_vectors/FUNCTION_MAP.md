# CPU Vector Function Map

| Property | Value |
|----------|-------|
| Component | CPU Vector Function Map |
| Location | Bank $FF |
| Address Range | $FFFFE0 - $FFFFFF |
| Size | 32 bytes |


**Sources:** `GSFirmware/Monitor/autostart.aii`, `GSFirmware/Monitor/BRAM.INTR071.aii`
**ROM Location:** Bank $FF ($C070-$C085, $FA40-$FAA6, $FFFFE4-$FFFFFF)

---

## Vector Trampoline Code ($C070-$C085)

These small trampolines set flags and dispatch to the main interrupt manager.

### TONBREAK - Native Break Handler

| Address | $C070 |
|---------|-------|
| **Size** | 4 bytes |
| **Entry** | Native mode BRK instruction executed |
| **Exit** | Jumps to INTMGRV with V=1 |
| **Purpose** | Mark interrupt as BRK, not IRQ |

```asm
$C070  TONBREAK:
$C070    SEP #$40        ; E2 40    Set V flag (indicates BRK)
$C072    OPCODE BVC      ; 50       Fall through (never taken, V=1)
         ; Falls through to TONIRQ
```

**Technical note:** The `OPCODE BVC` is actually a 2-byte BVC instruction where the displacement byte overlaps with TONIRQ's CLV opcode. This saves one byte while maintaining proper entry points.

---

### TONIRQ / TOEBRKIRQ - IRQ Handler Entry

| Address | $C074 |
|---------|-------|
| **Size** | 5 bytes |
| **Entry** | Native IRQ or Emulation IRQ/BRK |
| **Exit** | Jumps to INTMGRV with V=0 |
| **Purpose** | Entry point for maskable interrupts |

```asm
$C074  TONIRQ:
$C074  TOEBRKIRQ:
$C074    CLV             ; B8       Clear V flag (not a native BRK)
$C075    JMP >INTMGRV    ; 5C xx xx xx   Jump to interrupt manager
```

**Note:** Both TONIRQ and TOEBRKIRQ share the same code. The V flag distinguishes:
- V=0: Normal IRQ (or emulation mode BRK, detected via B bit on stack)
- V=1: Native mode BRK (set by TONBREAK falling through)

---

### TONABORT / TOEABORT - ABORT Signal Handler

| Address | $C07E / $C080 |
|---------|---------------|
| **Size** | 4 bytes each |
| **Entry** | ABORT signal asserted |
| **Exit** | Jumps to CPABRTDISP with C=1 |
| **Purpose** | Handle memory protection violations |

```asm
$C07E  TONABORT:
$C07E  TOEABORT:
$C07E    SEC             ; 38       Set C flag (indicates ABORT)
$C07F    OPCODE BCC      ; 90       Fall through (never taken, C=1)
         ; Falls through to TONCOP/TOECOP
```

---

### TONCOP / TOECOP - COP Instruction Handler

| Address | $C082 / $C084 |
|---------|---------------|
| **Size** | 5 bytes |
| **Entry** | COP instruction executed |
| **Exit** | Jumps to CPABRTDISP with C=0 |
| **Purpose** | Software interrupt for system calls |

```asm
$C082  TONCOP:
$C084  TOECOP:
$C082    CLC             ; 18       Clear C flag (indicates COP)
$C083    JMP >CPABRTDISP ; 5C xx xx xx   Jump to COP/ABORT dispatcher
```

---

## COP/ABORT Dispatcher

### CPABRTDISP - Route COP vs ABORT

| Address | (Bank $FF) |
|---------|------------|
| **Entry** | C=0 for COP, C=1 for ABORT |
| **Exit** | Jumps to COPMGRV or ABORTMGRV |
| **Purpose** | Dispatch COP and ABORT to separate managers |

```asm
CPABRTDISP:
         BCC @1          ; 90 03    Branch if COP (C=0)
         JMP >ABORTMGRV  ; 5C xx xx xx   Jump to abort manager
@1:      JMP >COPMGRV    ; 5C xx xx xx   Jump to COP manager
```

---

## Unknown COP/ABORT Handlers

### UCOPHNDLR / UABORTHNDLR - Default Handlers

| Address | (Bank $FF) |
|---------|------------|
| **Entry** | Unknown COP or ABORT received |
| **Exit** | Simulates BRK for monitor display |
| **Purpose** | Handle unregistered COP/ABORT |

```asm
UABORTHNDLR:
UCOPHNDLR:
         CLC             ; 18       Which type of COP?
         XCE             ; FB       Switch E and C bits
         BCS @1          ; B0 xx    Branch if was emulation mode
         SEP #$40        ; E2 40    Native mode: set V for BRK
         BRA INTHNDLR    ; 80 xx    Enter interrupt handler

@1:      XCE             ; FB       Back to emulation mode
         CLV             ; B8       Clear V
         PLA             ; 68       Get pushed status
         ORA #$10        ; 09 10    Set B bit (simulate BRK)
         PHA             ; 48       Push modified status
         ; Fall through to INTHNDLR
```

---

## Main Interrupt Handler

### INTHNDLR - Interrupt Manager Entry

| Address | (Bank $FF) |
|---------|------------|
| **Entry** | V=1 for BRK, V=0 for IRQ/other |
| **Exit** | Returns via RTI after processing |
| **Purpose** | Central interrupt dispatcher |

```asm
INTHNDLR:
         ; Switch to native mode
         CLC             ; 18       Prepare for native mode
         XCE             ; FB       Enter native mode
         REP #$30        ; C2 30    16-bit A and X/Y

         ; Save state
         PHP             ; 08       Save emulation status
         PHB             ; 8B       Save data bank
         PEA $E1E1       ; F4 E1 E1 Push $E1E1
         PLB             ; AB       Pull (discard low)
         PLB             ; AB       Set DBR = $E1

         ; Save registers
         STA |irq_A      ; 8D xx xx Save accumulator
         LDA SHADOW      ; AD 35 C0 Get shadow registers
         STA |irq_shadow ; 8D xx xx Save them
         ORA #$8000      ; 09 00 80 Force fast speed
         AND #$9F3E      ; 29 3E 9F Force I/O and text shadow
         STA SHADOW      ; 8D 35 C0 Apply settings
         STX |irq_X      ; 8E xx xx Save X
         STY |irq_Y      ; 8C xx xx Save Y
         TDC             ; 7B       Get direct page
         STA |irq_D      ; 8D xx xx Save it
         LDA #$0000      ; A9 00 00 Zero direct page
         TCD             ; 5B       Apply it

         ; Continue to interrupt source detection...
```

**Interrupt source check order:**
1. Quick BRK test (V flag)
2. SCC (AppleTalk/Serial) - highest priority
3. MIDI polling
4. VGC scan line
5. Ensoniq DOC sound
6. VBL (vertical blank)
7. Mouse
8. Quarter-second timer
9. ADB data register events
10. One-second timer
11. External VGC
12. Other/default handler

---

## RESET Handler

### RESET - System Reset Entry

| Address | $FA62 |
|---------|-------|
| **Size** | ~68 bytes to PWRUP |
| **Entry** | Hardware RESET signal |
| **Exit** | Boots system or enters monitor |
| **Purpose** | Initialize system on power-up or reset |

```asm
$FA62  RESET:
$FA62    LDA #$01        ; A9 01    Enable alt mem read
$FA64    TSB NEWVIDEO    ; 0C 29 C0 Set NEWVIDEO bit 0
         ; Padding to $FA67

$FA67  FBBYTE EQU *+1    ; Entry point $FA68
$FA67    LDA #$FB        ; A9 FB    Compatibility byte
$FA69    SEI             ; 78       Disable interrupts
$FA6A    CLD             ; D8       Clear decimal mode
$FA6B    TCS             ; 1B       Reset stack to $01FF
$FA6C    JSR NEWRESET    ; 20 xx xx Initialize 65816 mode
$FA6F    LDA #$0C        ; A9 0C    //e memory state
$FA71    STA STATEREG    ; 8D 68 C0 Set up memory mapping
$FA74    LDY #9          ; A0 09    CODE=INIT
$FA76    JSR GOTOBANKFF  ; 20 xx xx Machine init code
$FA79    LDA CLRROM      ; AD xx C0 Turn off extension ROM
$FA7C    BIT KBDSTRB     ; 2C 10 C0 Clear keyboard
$FA7F    JSR T480CARD    ; 20 xx xx Check 80-column preference
$FA82    BNE @1          ; D0 03    Skip if 40 columns
$FA84    JSR TSTFORCUR4  ; 20 xx xx Switch to 80 columns
@1:
$FA87    JSR DONEWBELL2  ; 20 xx xx Beep (delay for key bounce)
$FA8A    LDA SOFTEV+1    ; AD F3 03 Check warm start marker
$FA8D    EOR #$A5        ; 49 A5    XOR with complement
$FA8F    CMP PWREDUP     ; CD F4 03 Compare with power-up byte
$FA92    BNE PWRUP       ; D0 xx    Branch if cold start
$FA94    LDA SOFTEV      ; AD F2 03 Check if cold start done
$FA97    BNE NOFIX       ; D0 xx    Branch if warm start
$FA99    LDA #$E0        ; A9 E0    Check if pointing at BASIC
$FA9B    CMP SOFTEV+1    ; CD F3 03 Compare high byte
$FA9E    BNE NOFIX       ; D0 xx    Not BASIC, warm start
$FAA0    LDY #3          ; A0 03    Point at warm start
$FAA2    JMP NEWFIXSEV   ; 4C xx xx Do cold start
```

---

### PWRUP - Cold Start Handler

| Address | $FAA6 |
|---------|-------|
| **Entry** | Cold boot detected |
| **Exit** | Boots from selected device |
| **Purpose** | Initialize system from scratch |

```asm
$FAA6  PWRUP:
$FAA6    JSR NEWRESET2   ; 20 xx xx Clear memory, show Apple IIgs

         ; Set up page 3 vectors
$FAA9    LDX #5          ; A2 05    5 bytes to copy
@1:
$FAAB    LDA PWRCON-1,X  ; BD xx xx Get default vector
$FAAE    STA BRKV-1,X    ; 9D F0 03 Store in page 3
$FAB1    DEX             ; CA       Next byte
$FAB2    BNE @1          ; D0 F7    Loop until done
$FAB4    BRA WHO2BOOT    ; 80 xx    Determine boot device
```

---

### NOFIX - Warm Start Handler

| Address | $FADE |
|---------|-------|
| **Entry** | Warm boot detected |
| **Exit** | Jumps through SOFTEV |
| **Purpose** | Resume after warm reset |

```asm
$FADE  NOFIX:
$FADE    JSR WARMUPAPTALK ; 20 xx xx Warm-start AppleTalk
$FAE1    JMP (SOFTEV)     ; 6C F2 03 Continue through soft vector
```

---

## Boot Device Selection

### WHO2BOOT - Select Boot Device

| Address | $FAE4 |
|---------|-------|
| **Entry** | After PWRUP initialization |
| **Exit** | Boots from configured device |
| **Purpose** | Read battery RAM boot preference |

```asm
$FAE4  WHO2BOOT:
$FAE4    LDA >USERSLTST  ; AF xx xx xx Get startup slot preference
$FAE8    BEQ SCAN2BOOT   ; F0 xx    0 = scan for bootable device
$FAEA    CMP #$8         ; C9 08    8=RAMdisk, 9=ROMdisk, A=AppleTalk
$FAEC    BCC WHO2BOOT2   ; 90 xx    <8 = specific slot
$FAEE    BRA MAYBEAPTALK ; 80 xx    >=8 = check AppleTalk
```

---

## Interrupt Exit Routines

### IRQDONE2 - Internal Interrupt Exit

| Address | (Bank $FF) |
|---------|------------|
| **Entry** | Internal interrupt fully serviced |
| **Exit** | Returns to interrupted code |
| **Purpose** | Clean exit without user handler |

```asm
IRQDONE2:
         LDA #$E1        ; A9 E1    Data bank back to E1
         PHA             ; 48
         PLB             ; AB

         LDA LCBANK1     ; AD 8B C0 Write-enable language card
         LDA LCBANK1     ; AD 8B C0 (twice for write enable)

         LDA |irq_state  ; AD xx xx Restore state register
         STA STATEREG    ; 8D 68 C0

         DEC |IRQ_ACTIVE ; CE xx xx Mark IRQs no longer active

         REP #$30        ; C2 30    16-bit mode
         STZ |IRQ_INTFLAG ; 9C xx xx Clear interrupt flags

         LDA |irq_S      ; AD xx xx Restore stack pointer
         TCS             ; 1B

         LDA |irq_db     ; AD xx xx Get saved DB and E bit
         PHA             ; 48       Push for later
         ; Continue to IRQDONE4...
```

### IRQDONE4 - Final Exit Sequence

```asm
IRQDONE4:
         LDA |irq_D      ; AD xx xx Restore direct page
         TCD             ; 5B
         LDY |irq_Y      ; AC xx xx Restore Y
         LDX |irq_X      ; AE xx xx Restore X
         LDA |irq_shadow ; AD xx xx Restore shadow registers
         STA SHADOW      ; 8D 35 C0

         SEP #$20        ; E2 20    8-bit A
         LDA |irq_emulstkptr ; AD xx xx Restore emu stack ptr
         STA >alemstkptr ; 8F 01 01 00
         JSR SETTEXT2REG ; 20 xx xx Protection
         REP #$20        ; C2 20    Back to 16-bit A

         LDA |irq_A      ; AD xx xx Restore A
         PLB             ; AB       Restore data bank
         PLP             ; 28       C = E bit
         BCS @1          ; B0 xx    Branch if emulation
         RTI             ; 40       Return from native interrupt

@1:      XCE             ; FB       Switch to emulation mode
         JMP >RTI~Bnk00  ; 5C 71 C0 00  RTI from bank 0
```

---

## RTI Location

### RTI~Bnk00 - Emulation Mode Return

| Address | $C071 |
|---------|-------|
| **Entry** | Emulation mode, stack ready for RTI |
| **Exit** | Returns to interrupted code |
| **Purpose** | RTI from known bank for emulation mode |

```asm
$C071  RTI~Bnk00:
$C071    RTI             ; 40       Return from interrupt
```

**Why is this needed?**

In emulation mode, RTI pops only 3 bytes (PCL, PCH, P) without a bank byte. The processor continues execution in the current program bank. By jumping to this RTI in bank $00, we ensure the interrupted code resumes in its original bank (the stack contains the correct PC, and execution continues from bank $00's low memory which is where most emulation-mode code runs).

---

## Old Compatibility Entry Points

### OLDIRQ - Legacy IRQ Entry

| Address | $FA40 |
|---------|-------|
| **Size** | 3 bytes |
| **Purpose** | Backward compatibility |

```asm
$FA40  OLDIRQ:
$FA40    JMP TOEBRKIRQ   ; 4C 74 C0 Redirect to new handler
```

### OLDBRK - Legacy BRK Entry

| Address | $FA59 |
|---------|-------|
| **Size** | 6 bytes |
| **Purpose** | Display BRK message and enter monitor |

```asm
$FA59  OLDBRK:
$FA59    LDY #$93        ; A0 93    Message index for BRK
$FA5B    JSR GOTOBANKFF  ; 20 xx xx Print message
$FA5E    BRA OLDBRK2     ; 80 xx    Enter monitor
```

### BREAK - BRK Register Save

| Address | $FA4C |
|---------|-------|
| **Size** | 13 bytes |
| **Purpose** | Save registers on BRK for monitor |

```asm
$FA4C  BREAK:
$FA4C    PLP             ; 28       Restore status
$FA4D    JSR SAV1        ; 20 xx xx Save registers
$FA50    PLA             ; 68       Get PCL
$FA51    STA PCL         ; 85 xx    Save it
$FA53    PLA             ; 68       Get PCH
$FA54    STA PCH         ; 85 xx    Save it
$FA56  GOBRK~Bnk00:
$FA56    JMP (BRKV)      ; 6C F0 03 Jump through BRK vector
```

---

## Size Summary

| Region | Start | End | Size | Purpose |
|--------|-------|-----|------|---------|
| Trampolines | $C070 | $C085 | 22 | Vector entry code |
| Compatibility | $FA40 | $FA61 | 34 | Old monitor entry points |
| RESET | $FA62 | $FAA5 | 68 | Reset handler |
| PWRUP | $FAA6 | $FADC | 55 | Cold start |
| Native Vectors | $FFE4 | $FFEF | 12 | Native mode vectors |
| Emu Vectors | $FFF4 | $FFFF | 12 | Emulation mode vectors |