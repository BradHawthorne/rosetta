# prim.graphics.scb_per_scanline_replicate -- CANONICAL SPEC (per-scanline SCB shadow + magnification replication)

**CANONICAL PRIMITIVE:** `prim.graphics.scb_per_scanline_replicate`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S source-input distillation of CloseView GS (Don J. Brady 1989-91). Owned-redrawn.
> The IIgs Super-Hi-Res screen carries a per-scanline control-byte array (SCB: bit7 = 640-mode, bit5 = fill-mode,
> bit4 = interrupt, low nibble = palette index), one byte per displayed line. To magnify, SHADOW the source SCBs,
> then REPLICATE each source SCB across the P scan-lines its magnified row occupies, so per-line mode/palette is
> preserved through the zoom; intercept the SCB toolbox calls to keep the shadow authoritative.

## ALGORITHM (language-neutral, owned-redrawn)

1. SHADOW: copy the live SCB array ($E19D00, 200 bytes) into a virtual SCB array on enable (SaveSCBs); restore on
   disable (RestoreSCBs).
2. INTERCEPT the SCB toolbox calls (SetSCB/GetSCB/SetAllSCBs): when magnifying, route reads/writes to the VIRTUAL
   SCBs (so the application sees a consistent unmagnified SCB model) with a scan-line bounds check (>=200 => bad-
   scan-line error $0452), and flag the live SCBs dirty.
3. REPLICATE on update (UpdateSCBs): starting at the magnified region's top, write each virtual SCB into P
   consecutive live SCBs (the same mode/palette for all P magnified lines), until 200 live lines are filled.
4. MODE-SWITCH detect: SetAllSCBs compares the new 640-bit against the current (live or virtual) and, on a change,
   signals a 320<->640 mode switch so the rest of the engine rebuilds its tables/geometry.

## DATA MODEL

- Live SCBs: 200 bytes at $E19D00 (one per scanline).
- Virtual SCBs: a 200-byte shadow.
- SCB byte: bit7=640, bit6 reserved, bit5=fill, bit4=scanline-IRQ, bits0-3=palette.
- power P: the replication factor.

## INVARIANTS

- I1: every magnified row's P live SCBs carry the SAME mode/palette as its source SCB. (oracle: output)
- I2: SCB reads/writes while magnifying hit the VIRTUAL array, not the live one. (oracle: side-effect)
- I3: scan-line index >= 200 returns the bad-scan-line error, never writes out of bounds. (oracle: errcode-value)
- I4: a change in the 640 mode bit triggers a mode-switch rebuild. (oracle: state)
- I5: disable restores the live SCBs from the shadow byte-exactly. (oracle: side-effect)

## EVIDENCE

SaveSCBs/RestoreSCBs (the shadow), UpdateSCBs (the per-power replicate loop filling 200 live SCBs), MySetSCB/MyGetSCB
(virtual-array routing + the $0452 bad-scan-line gate), MySetAllSCBs (the 640-bit mode-switch compare). The equ
SCBData=$E19D00. owned-redrawn, MODE-S.

## PROVENANCE

GS/OS 6.0.1 CloseView GS Core.aii/Patches.aii (Don J. Brady 1989-91). (C) Apple 1989-1992. occ. 1. MODE-S; owned-redrawn.
