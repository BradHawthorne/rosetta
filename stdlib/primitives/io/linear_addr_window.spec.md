# prim.io.linear_addr_window -- CANONICAL SPEC (kernel / flat 24-bit auto-increment RAM-card window)

TAGS: {level: kernel, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED. Behavior SPEC of the idiom, re-stated in our own words.

## ALGORITHM (language-neutral)
The access protocol for a LINEAR-RAM expansion card reached through a small fixed softswitch window that fronts a much larger flat internal RAM (here up to 24 bits = 16 MB). FOUR host-visible registers: a 3-byte ADDRESS LATCH {ADDR-LO, ADDR-MID, ADDR-HI} holding a flat little-endian byte address into the card's internal RAM, and one DATA WINDOW. Unlike a register-file GLU (prim.io.glu_register_port) there is NO control/select register and NO space-select bit -- the card has exactly one flat address space. You (1) write the 24-bit start address into the three latch bytes (lo first or any order -- they are independent latches), then (2) read or write the DATA WINDOW repeatedly; the card's internal address AUTO-INCREMENTS after EVERY data access, read or write alike, so successive accesses walk the flat space with no host-side address arithmetic on the card side.

The window is addressed via a SLOT-RELATIVE SOFTSWITCH offset: the four registers live at the per-slot device-softswitch bytes ($C0n8..$C0nB for slot n), reached from a fixed base ($BFF8) plus an index X = ($88 | (slot & 7)<<4). So `base+X` resolves to the correct slot's window. The driver computes X once (get-slot-offset) and uses indexed addressing for every latch/window touch.

Block devices scale a block number to a byte address by a single left-shift class (here block# << 9 = *512, realized as one `asl` of the block# into the mid/hi latch bytes with the low latch byte = 0, because a 512-byte block boundary is a clean 9-bit shift).

Three composable leaves:
- SET-ADDRESS: write {lo,mid,hi} into the three latch registers (block#<<9 -> mid/hi, lo=0 for block-aligned).
- READ-NEXT: a SINGLE read of the data window (no dummy/double read -- the card is not pipelined); the latch self-advances.
- WRITE-NEXT: a single write of the data window; the latch self-advances.

## DATA MODEL
- four softswitch registers at the per-slot $C0n8..$C0nB: ADDR-LO ($BFF8+X), ADDR-MID ($BFF9+X), ADDR-HI ($BFFA+X), DATA-WINDOW ($BFFB+X).
- the slot index X = $88 | ((slot & 7) << 4) -- maps slot n -> the $C0n8 softswitch band from the $BFF8 base.
- the internal space: a flat byte-addressable RAM up to 2^24 bytes (16 MB), single address space, no register file, no select bit.
- 8-bit data window; the host enters these leaves in 8-bit memory mode (sep #$20) even inside a 16-bit driver -- the M-bit discipline is part of the contract (the address-set arithmetic is 16-bit; the window streaming is 8-bit).

## INVARIANTS
- FLAT 24-BIT ADDRESS, THREE INDEPENDENT LATCH BYTES: the address is set by writing lo/mid/hi to three separate softswitch registers; there is no control register and no read-back ordering dependency among them. (slinky writes lo=0 last; the order among the three is free because each is its own latch.)
- SINGLE-READ, NOT DOUBLE: a data-window read returns the addressed byte directly -- there is NO pipeline stale-read (the readb macro is a bare `lda >slinky,x`). This is the load-bearing DIFFERENCE from glu_register_port (whose reads are always {dummy,real}). Adding a dummy read here would SKIP a byte (the latch auto-incremented past it).
- AUTO-INCREMENT ON EVERY ACCESS, READ AND WRITE: the internal latch advances after each window touch regardless of direction; the host never re-writes the address mid-stream within a contiguous run.
- SLOT-RELATIVE ADDRESSING IS MANDATORY: the window must be touched via base+X where X encodes the slot; touching the bare $BFF8 base (X=0) hits slot 0's softswitches, the wrong card. (gso computes X = slot<<4 | $88 once per call.)
- 512-BYTE BLOCK == 9-BIT SHIFT: block# -> byte address is block#<<9; realized as one `asl` of block# spilling into ADDR-MID/HI with ADDR-LO=0. A non-512 block size breaks this scaling (the driver fixed block size at 512 -- see prim.io.block_io_validate).
- M-BIT SPLIT: address arithmetic is done in 16-bit M, the window stream in 8-bit M; the transition (sep/rep #$20) brackets the burst.

## EVIDENCE
slinkadd=$BFF8 / slinky=$BFFB equates. gso: `lda [dib],y (slot) / and #7 / asl x4 / ora #$88 / tax`. read/write address-set: `lda blk_num / asl A / sta >slinkadd+1,x (mid) / xba / sta >slinkadd+2,x (hi) / lda #0 / sta >slinkadd,x (lo)`. The readb macro `lda >slinky,x` (single read, no dummy) and writeb `sta >slinky,x` -- both rely on the post-access auto-increment (the loop never re-sets the address within a block). format's zero-fill sets all three latch bytes to 0 then writes $200 bytes per block through the window -- the degenerate broadcast case confirming the auto-increment is per-write.

## PROVENANCE
GS/OS 6.0.1 Slinky (RAM card) Driver slinky.aii v1.01 -- MVS (initial v0.91, 06/01/90), GAB (cleanups/firmware-probe), SS (downsize options, v1.01 final 1-Apr-93). (c) Apple 1990-1993. occ. 1. Behavior understanding; no Apple code copied. The FLAT-LINEAR pole of the io/ HW-register-port family (sibling of the register-file glu_register_port): a 24-bit linear address latch + a single auto-increment data port - the canonical linear auto-increment scanout-window shape.

## IMPL (LAYER 2)

; ===== prim.io.linear_addr_window -- flat 24-bit auto-increment RAM-card window =====
; OWNED, RE-AUTHORED. Re-drawing of the Slinky $BFF8-$BFFB linear-RAM access idiom.
; FOUR softswitch regs: 3 address-latch bytes + 1 auto-increment data window. NO control
; register, NO space-select, SINGLE read (not double). Slot-relative via X = $88|slot<<4.
;
; Parameters: &base = the window base ($BFF8); &lo/&mid/&hi/&data = +0/+1/+2/+3 offsets.
; INPUT for _WinSlotOffset: A = slot number.  OUTPUT: X = the slot softswitch index.
        MACRO
&lab    _WinSlotOffset                ; A=slot -> X=$88|(slot&7)<<4
&lab    and   #7
        asl   a
        asl   a
        asl   a
        asl   a
        ora   #$88
        tax
        MEND
; Set the 24-bit flat address (here from a 512-block#: block<<9 = mid/hi, lo=0).
; INPUT: A = block number; X = slot offset.  Enter 16-bit M for the shift.
        MACRO
&lab    _WinSetBlockAddr &base
&lab    asl   a                       ; block# << 1 spills into mid/hi after xba
        sep   #$20                    ; 8-bit for the byte latches
        sta   &base+1,x               ; ADDR-MID = middle 8 bits
        xba
        sta   &base+2,x               ; ADDR-HI  = high 8 bits
        lda   #0
        sta   &base+0,x               ; ADDR-LO  = 0 (block aligned)
        MEND
; READ one byte from the window (single read; the latch self-advances). X=slot offset.
        MACRO
&lab    _WinReadNext &base
&lab    lda   &base+3,x               ; the data window; auto-increments after
        MEND
; WRITE one byte to the window (single write; the latch self-advances).
        MACRO
&lab    _WinWriteNext &base
&lab    sta   &base+3,x
        MEND
; NOTE: contrast prim.io.glu_register_port -- THAT port's read is ALWAYS double
; (dummy,real); THIS port's read is single. They are the two poles of the io/ HW-port
; family (flat-linear vs register-file-with-handshake).
