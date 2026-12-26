# prim.io.interrupt_forbid_semaphore — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.interrupt_forbid_semaphore`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## algorithm
AppleTalk exposes RamForbid (block completion routines / interrupt callbacks) and RamPermit (re-allow) as RE-ENTRANT, COUNTED operations: nested Forbid/Permit pairs must not actually re-forbid or prematurely permit the underlying transport. The semaphore maintains a ForbidCount: Forbid only ISSUES the card's hardware-forbid command when the count transitions 0->1 (the first forbid); deeper forbids just increment. Permit only issues the card's hardware-permit when the count transitions 1->0 (the last permit); a permit while still nested (count stays >0) only decrements. Each handler saves/restores ALL registers + the M/X width bits + the data bank (it runs as an intercepted vector in arbitrary caller context), forces long A/X/Y, does the count test, optionally JSLs the card call-gate with the forbid/permit command value, and returns via RTL. The forbid command value passed to the card is $FFFF and permit is $4000 (the card-firmware/DoRight ABI; these were tuned by dated fixes from $0080/$0040).

## data model
ForbidCount = a signed word semaphore (0 = permitted). Forbid value to card = $FFFF (in A on the call-gate JSL). Permit value = $4000. The card call (prim.io.card_call_gate) is the issuer; CardIsDead swallows forbid/permit so the count bracket survives a dead card. Each handler: pha/phx/phy/php/phb prologue, plb/plp/ply/plx/pla epilogue, RTL.

## invariants
- the card's hardware forbid is issued ONLY on the 0->1 count edge; nested forbids only increment (re-issuing would over-forbid / desync the card).
- the card's hardware permit is issued ONLY on the 1->0 count edge; a permit while count>0 only decrements (permitting early re-enables interrupts the outer forbid still needs blocked).
- Forbid INCREMENTS AFTER the (conditional) card call; Permit DECREMENTS BEFORE the test (dec ForbidCount / bne forbidden) — the order makes the bracket symmetric (a Permit that hits 0 issues the card permit).
- each handler is fully register/width/bank transparent (it is an intercepted $E11018/$E1101C vector, entered in arbitrary context) — save ALL regs + php + phb, restore in reverse.
- a dead card SWALLOWS forbid/permit (CardIsDead returns without error for them) so the count keeps bracketing correctly even after the transport is gone.
- the forbid/permit command VALUES are a card-firmware ABI ($FFFF / $4000) — tuned by dated fixes (2-Sep-92 $0080->;5-Sep-92 forbid->$FFFF for DoRight 2.0b1C.3); they are not arbitrary.

## evidence
Forbid (ETalk.aii): prologue pha/phx/phy/php/phb/phk/plb; `rep #$30`; `lda ForbidCount/bne forbidden`; `lda #$FFFF/jsl ToCard`; forbidden: `lda >ForbidCount/ina/sta >ForbidCount`; epilogue. Permit: prologue; `rep #$30`; `dec ForbidCount/bne forbidden`; `lda #$4000/jsl ToCard`; forbidden: epilogue. Dated comments: '(was $0080 2-Sep-92)' / 'Changed the code for Forbid to $FFFF for DoRight 2.0b1C.3 (5-Sep-92 DAL)'. RamForbid=$E11018 / RamPermit=$E1101C patched to ToForbid/ToPermit in Patch.

## provenance
Mark S. Day (MSD), David A. Lyons (DAL); Apple 1992. EtherTalk driver ETalk.aii (Forbid/Permit/ForbidCount). MODE-S owned-redrawn. occ. 1.

## improvement note
bugfix-encoded: the forbid/permit command VALUES were re-tuned twice by dated fixes (2-Sep-92, 5-Sep-92) to match what the DoRight AppleTalk layer expects — the canonical entry freezes the EDGE-ONLY-issue invariant and records the ABI-value evolution.
