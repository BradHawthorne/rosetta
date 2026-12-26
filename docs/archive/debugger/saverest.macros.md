# saverest.macros

**Lines:** 183

**Purpose:** Macros to save and restore the complete 65816 CPU state when entering/exiting the debugger.

## SaveReg Macro

Saves: e, P, B, D, S, A, X, Y, M, Q (uses 3 bytes of user stack)

### Sequence

1. PHB/PHP - save user's data bank and processor status
2. PHK/PLB - switch to debugger's bank
3. Clear InRT flag (no longer in real-time mode)
4. STA AT - save low accumulator
5. SEP #$20 - switch to 8-bit accumulator
6. PLA -> PT - pull and save P from stack
7. CLC/XCE - switch to native mode (user's e bit -> carry)
8. CLD/CLI - clear decimal, enable interrupts
9. XBA/STA AT+1 - save high byte of accumulator
10. PLA -> BT - pull and save data bank
11. REP #$30 - switch to 16-bit mode
12. STX XT / STY YT - save X and Y
13. TDC -> DT / TSC -> ST - save D and S
14. Load xDEBUG_D/xDEBUG_S - switch to debugger's own D and S
15. ROR -> eT - save emulation flag (carry -> bit 7)
16. Save ALTCHR -> CT, set alt char set
17. Save MSTATE -> MT
18. Compose QT from CYA and SHADOW (speed + shadow state)
19. Set CYA bit 7 (fast speed)

## RestoreReg Macro

Reverses SaveReg:

1. Restore user stack pointer (handles emulation/native)
2. Restore MSTATE (with P2 state handling)
3. Restore CYA speed bit from QT
4. Restore SHADOW register (strip speed, handle text shadow)
5. Restore ALTCHR if was clear
6. Load eT -> carry (emulation flag)
7. Load PT, BT onto stack
8. REP #$30, restore DT -> D, YT -> Y, XT -> X, AT -> A
9. SEI (disable interrupts for critical section)
10. PLB (restore data bank)
11. Handle emulation/native mode transition via XCE
12. PLP (restore processor status)

## Hardware Registers Managed

| Register | Address | Purpose |
|----------|---------|---------|
| ALTCHR | $C01E/$C00E/$C00F | Character set |
| CYA | $C036 | Processor speed |
| SHADOW | $C035 | RAM shadowing |
| MSTATE | $C068 | Machine state |
| P2STATE | $C037 | Slot/P2 state |
