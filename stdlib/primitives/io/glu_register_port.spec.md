# prim.io.glu_register_port - CANONICAL SPEC (kernel / hardware-access idiom)

TAGS: {level: kernel, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

## ALGORITHM (language-neutral)
The three-register access protocol for a memory-mapped peripheral reached through an address-latching GLU (General Logic Unit): a small set of host-visible ports {ADDRESS-LATCH, CONTROL/STATUS, DATA-WINDOW} stands in front of a much larger internal register/RAM file. You never address the internal file directly; you (1) write the internal sub-address into the ADDRESS-LATCH, (2) write the CONTROL register to select WHICH internal space (register-file vs sample-RAM) and WHETHER the latch auto-increments after each data access -- OR-ing in a set of side-band bits that ALSO live in the control register (here the 4-bit system-volume image, which must be preserved on every control write), and (3) read or write the DATA-WINDOW, which performs the actual internal transfer.

The load-bearing detail is the READ HANDSHAKE. The GLU pipelines: the FIRST data read after pointing the latch returns STALE data (the value latched before the address took effect); the meaningful value comes from the SECOND read. So every register/RAM READ is a DUMMY READ followed by the REAL READ. Writes have no such delay (a single write to the data window is sufficient).

Four composable leaves:
- ACCESS-REGISTER (set up to touch the internal register file): latch := subAddr; control := (auto-incr | REGISTER-select | sideband).
- ACCESS-RAM (set up to touch internal sample RAM): latch := subAddr; control := (auto-incr | RAM-select | sideband).
- READ-NEXT: dummy-read the data window, then real-read it (with auto-incr set, the latch advances so successive REAL reads walk the space).
- WRITE-NEXT: write the data window (auto-incr advances the latch).
- FILL-N: write the SAME byte to N successive registers (write-next in a count loop) -- the broadcast-write helper.
- DISABLE-INCREMENT: rewrite the control register clearing only the auto-increment bit while preserving the select + sideband bits (read-modify-write of the control register's mode field) -- used to poke one register without disturbing a walk.

## DATA MODEL
- three ports: ADDRESS-LATCH (write-only sub-address), CONTROL/STATUS (R/W: bit fields = {space-select, auto-increment, a sideband value, a BUSY status bit}), DATA-WINDOW (R/W into the selected internal space at the latched sub-address).
- the sideband value (the 4-bit system-volume) is a PERSISTENT field of the control register that EVERY control write must re-OR-in (it is not re-derivable from the write itself).
- the internal space: a register file (here 0..$FF of DOC control/freq/vol/etc) AND a separate sample-RAM space (here 64K), selected by the space-select bit.

## INVARIANTS
- READ IS DOUBLE: a register/RAM read is ALWAYS {dummy-read, real-read}; the first read after an address change is stale and MUST be discarded. (RdSReg/RdSRAM both `lda data` then `lda data`; the second is the value.) Omitting the dummy read returns the previous location's content -- a silent data corruption, not a crash.
- WRITE IS SINGLE: a data-window write takes effect immediately (no double-write needed; Fill32/WrtSNxt write once per location).
- SIDEBAND PRESERVED ON EVERY CONTROL WRITE: each control-register write must OR in the live sideband (system-volume) image, or the volume is silently zeroed/changed. (Every `sta GStatReg` is preceded by `ora IRQ_Volume`.)
- AUTO-INCREMENT IS A MODE, NOT A FLAG-PER-ACCESS: set it once in the control register; thereafter every data access advances the latch. To poke a single location mid-walk, clear-and-restore the increment bit (dis_incr), don't re-latch each time.
- LATCH-THEN-SELECT ORDER: the sub-address latch is written BEFORE the control register selects the space + enables access; the control write is what 'arms' the data window. Reversing the order can transfer to the wrong sub-address.
- 8-BIT DATA, 16/8-BIT HOST: the data window is byte-wide; the host enters these leaves in 8-bit memory mode (sep #$20) even though the surrounding tool is 16-bit -- the M-bit discipline is part of the contract.

## EVIDENCE
AccSReg/AccSRAM (SOUND.AII) latch `gadrl` from X then `ora IRQ_Volume / sta GStatReg` with GPtrInc|GRegSel or GPtrInc|GRAMSel. SRead is `lda GDatReg` (dummy) falling into RdSNxt `lda GDatReg` (real) `rtl`. WrtSNxt is `sta GDatReg / rtl`. Fill32 is `ldx #$20 / sta GDatReg / dex / bne`. dis_incr reads GStatReg, `and #$D0` (keep select+vol bits, drop incr), re-ORs IRQ_Volume, writes back. The Snd.Equ bit equates (GPtrInc=$20, GRAMSel=$40, GRegSel=$00, Gvol=$0F, GBusy=$80) name the control-register fields. Every codec touch in StartSound/SetGCB/ServeGen/stopsound/SetUpDOC re-uses this exact {gadrl, gstatreg|=vol, gdatreg dummy/real} sequence -- the recurrence (>30 sites) is the recognition signal.

## PROVENANCE
GS/OS 6.0.1 Sound Tool Set v3.0 SOUND.AII (AccSReg/AccSRAM/Rd*/Wrt*/Fill32/dis_incr) + Snd.Equ.aii GLU equates - Mike Askins, Steven Glass (Jun-1988); (c) Apple 1985-1991. occ. many (every DOC touch in the piece). Behavior understanding; no Apple code copied. THE founding io/ hardware-register-port primitive -- the canonical GLU-style address-latch + control + data-window register/RAM access protocol.

## IMPL (LAYER 2)

; ===== prim.io.glu_register_port - the address-latch + control + data-window protocol =====
; OWNED, RE-AUTHORED. Re-drawing of the Sound-GLU/Ensoniq-DOC access idiom.
; The peripheral is reached through 3 ports; a register/RAM READ is ALWAYS double
; (dummy then real); EVERY control write re-ORs the live sideband (volume) image.
;
; Parameters: &latch/&ctrl/&data = the 3 port addresses; &sideband = the live
; mode value to preserve (e.g. the 4-bit system volume); &incr/&ramsel/&regsel = bits.
; INPUT: X = internal sub-address.  Enter in 8-bit memory (sep #$20).
        MACRO
&lab    _GluAccess &latch,&ctrl,&sideband,&mode  ; &mode = (&incr | &ramsel|&regsel)
&lab    stx   &latch            ; latch the internal sub-address FIRST
        lda   #&mode            ; space-select | auto-increment
        ora   &sideband         ; preserve the persistent sideband (volume) field
        sta   &ctrl             ; arm the data window
        MEND
; READ one location (double-read: discard the stale first, return the second).
        MACRO
&lab    _GluReadNext &data
&lab    lda   &data             ; DUMMY read -- pipelined GLU returns stale here
        lda   &data             ; REAL read -- this is the value
        MEND
; WRITE one location (single write; auto-incr advances the latch).
        MACRO
&lab    _GluWriteNext &data
&lab    sta   &data
        MEND
; FILL &n successive locations with A.
        MACRO
&lab    _GluFill &data,&n
&lab    ldx   #&n
@fl     sta   &data
        dex
        bne   @fl
        MEND
; NOTE: dis_incr (clear only the auto-incr bit, preserve select+sideband) = a
; read-modify-write of &ctrl masking #$D0 then re-OR &sideband; trivial, inlined at use.
