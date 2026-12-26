# prim.io.card_call_gate — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.card_call_gate`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## algorithm
To hand a command off from 16-bit full-native host code to an 8-bit-entry slot COPROCESSOR card (here an EtherTalk card whose GS entry is at $Cn1E), the gate performs a fixed register/bank ceremony exactly once, in one place, so no caller open-codes it: (1) FIRST test a sticky CARD-DIED flag — if the card has died, do NOT touch the slot at all: a real call returns a fixed error ($0101 'invalid command') stored into the caller's param block at +2, while a Forbid/Permit (signalled by a register convention) is silently ignored; (2) save the command number; (3) drop the index registers to 8-bit and write the card's $Cn00 high byte into MSLOT ($0007F8) so the //e firmware MSLOT discipline is satisfied while the card's expansion ROM is active; (4) put slot*16 in X and $Cn00 in Y (the card-firmware register convention); (5) force the data bank to 0 (pea 0/plb/plb); (6) JML to the card's patched-at-startup $Cn1E entry. The $Cn00 base, the slot*16, the $Cn1E JML target, and the $Cn14 ProDOS entry are all DERIVED ONCE at install from the slot number (and->ora #$C000 to make $Cn00) and stored into the gate's self-modified operands.

## data model
CN00Val = $Cn00 (the card base, slot-derived). slotX10 = slot*16 (the X convention). CardJump = a `jml 0` whose operand+1 is patched to $Cn1E. CnProDOS = $Cn14 (the ProDOS-8 MLI entry the card also exposes). CnIntEntry = $Cn19 (the card's P8 interrupt handler, = $Cn1E eor #7). MSLOT = $0007F8. CardDiedFlag = a sticky word ($FFFF once dead). cmdlist = $80 DP long ptr to the caller's param block (error written at [cmdlist]+2).

## invariants
- MSLOT MUST be set to the card's $Cn00 high byte (8-bit store) BEFORE the JML — the //e firmware/IRQ machinery uses MSLOT to know which slot's expansion ROM is active; omitting it lets a stray expansion-ROM access land on the wrong card.
- the card is entered in 8-bit INDEX mode with slot*16 in X and $Cn00 in Y and the data bank forced to 0 — this is the card's fixed firmware register convention, not the host's; the gate adapts host-native regs to it.
- the CARD-DIED check is FIRST and SHORT-CIRCUITS the whole gate: a dead card is never JML'd-into; a real command returns error $0101 in the PB, a Forbid/Permit is swallowed (returning error for those would break the counting semaphore's bracket).
- all four slot-derived operands ($Cn00, slot*16, $Cn1E JML, $Cn14 ProDOS, $Cn19 int-entry) are computed ONCE at install from the slot and stored into self-modified code — the per-call path does no slot arithmetic.
- the command number is preserved across the 8-bit-MSLOT window (pushed before, pulled after) so the card receives it intact.

## evidence
ToCard (ETalk.aii): `ldx CardDiedFlag/bne CardIsDead`; then `pha` (save cmd), `sep #$20`, `lda CN00Val+1/sta >MSLOT`, `rep #$20`, `pla`, `ldx slotX10`, `ldy CN00Val`, `pea 0/plb/plb`, `CardJump jml 0` (patched). Patch derives: `ora #$C000` -> CN00Val; `ora #$001E` -> CardJump+1; `ora #$0014` -> CnProDOS; `eor #$0007` -> CnIntEntry; `lsr x4/and #$00F0` -> slotX10. CardIsDead: `tax/bne @doNothing` (Forbid/Permit swallowed), else `lda #$0101/ldy #2/sta [<cmdlist],y`.

## provenance
Mark S. Day (MSD), David A. Lyons (DAL); Apple 1992-93. EtherTalk driver ETalk.aii (ToCard/Patch/CardIsDead). MODE-S owned-redrawn, no Apple bytes copied. occ. 1.
