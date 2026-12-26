# prim.io.vbl_border_flash — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.vbl_border_flash`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Give a brief, frame-synchronized VISUAL flash of the screen border as a substitute for an audible cue (accessibility: 'visual indication of sounds'). (1) Establish the I/O data bank ($E0/$E1) so the $C0xx registers are addressable, and SAVE the live border color (the low nibble of the border/clock control register $C034). (2) For each flash phase, align to the video frame: read the free-running vertical line counter (VERTCNT $C02E), mask to the line bits, and spin until the beam passes a chosen scanline (a bounded spin -- capped iterations so a stuck counter cannot hang). (3) Force the border WHITE by TSB-ing the white mask ($0F) into the control register, wait a calibrated interval, force it BLACK by TRB-ing the same mask, wait again; repeat for the desired flash count. The calibrated wait forces the FPI to SLOW speed ($C036) so the delay is uniform regardless of the current CPU speed, then restores the speed. (4) RESTORE the original border color under an interrupt-disabled bracket (snapshot P, SEI, TRB the mask then TSB the saved color back, restore P) so an interrupt cannot interrupt the read-modify-write and leave the border a wrong color. The whole cue is driven around (not instead of) the sound emission, so a user gets the border flash whether or not the sound actually played.

## DATA MODEL
CLOCKCTL/border ($C034, low nibble = border color, the high nibble is other clock control bits that must be preserved -> use TSB/TRB of the $0F mask, never a bare store); VERTCNT ($C02E, the free-running vertical line counter, value & $7F << 1 vs a scanline threshold); the speed register ($C036, bit7 = slow); the saved original border color; the flash count + the per-phase wait constant.

## INVARIANTS
- the border color is the LOW NIBBLE of a shared control register -- changes MUST be read-modify-write (TSB/TRB the $0F mask), never a bare store, or the high-nibble clock-control bits are corrupted
- each flash phase is SYNCED to vertical blanking (spin on VERTCNT until past a scanline) so the flash is visible as a clean frame, not a mid-scan tear -- and the VBL spin is BOUNDED (a max iteration count) so a stuck/absent counter cannot hang the machine
- the timed wait forces the FPI to SLOW speed ($C036) for the delay so the flash duration is uniform across fast/slow machines, then restores the prior speed -- a delay loop without the speed-pin would flash 2.5x faster on an accelerated machine
- the original border color is RESTORED under SEI (the read-modify-write of $C034 is interrupt-atomic) so a concurrent interrupt cannot leave the border the wrong color after the cue
- VERTCNT is a FREE-RUNNING video timebase independent of CPU speed -- the sync reference must be the video counter, not a CPU loop (the same property free_counter_speed_ratio relies on)
- the cue is driven AROUND the sound emission (border flash even if the sound is silent/unavailable) and ONLY when the user opted in (the BRAM closed-captioning bit) and the sound is not mapped to silence/SysBeep

## EVIDENCE
ReqProc.aii BlinkTheBorder: `pea $E0E0 / plb plb` (I/O bank), `lda |ClockCtl / and #$0F / pha` (save border), then 4x { jsr WaitForVBL / lda #$0F / tsb |ClockCtl (white) / jsr Wait / jsr WaitForVBL / lda #$0F / trb |ClockCtl (black) / jsr Wait }, then `plx / php / sei / lda #$0F / trb |ClockCtl / txa / tsb |ClockCtl / plp` (atomic restore). WaitForVBL: `ldx #2800 / @wait lda |VERTCNT / and #$7F / asl a / cmp #220 / bcs @done / dex / bne @wait` (the bounded VBL spin). Wait: `ldy $c036 / lda #$80 / trb $c036 (slow) / ... delay ... / sty $c036` (the speed-pinned delay). handleSound gates it on `lda >$e102c0+$5e / lsr / bcs @noVisIndication` (the BRAM opt-in) + the not-silence/not-SysBeep skip. The 'Stolen from Patch2:Misc.tools.asm, VolumeIsZero' header. The 24/25-Jan-92 dated 'visual indication' design notes.

## PROVENANCE
GS/OS 6.0.1 Sound CDEV ReqProc.aii (BlinkTheBorder/WaitForVBL/Wait) -- David A. Lyons (DAL, 24-25-Jan-92), adapted from the Patch2 Misc.tools VolumeIsZero border flash. (C) Apple 1992. occ.1. Cross-ref free_counter_speed_ratio (the VERTCNT free-running-counter timebase, occ-bump). Visual-cue relevance: any subsystem that drives the border/$C034 against the VERTCNT frame timebase can emit a visual cue using exactly this VBL-synced border-RMW contract.
