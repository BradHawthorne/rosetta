# prim.system.stack_relocate_nesting - CANONICAL SPEC (kernel / deep-nesting stack relocator)

TAGS: {level: kernel, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Overcome the 65816's 256-byte page-1 stack limit for a subsystem that can re-enter itself deeply (synchronous dispatch + interrupt dispatch + completion callbacks nesting) by COPYING the live stack contents to a larger RAM region and switching the stack pointer there, then restoring on the way out -- with a NESTING COUNT so only the OUTERMOST entry relocates and the innermost-matching exit restores. On the FIRST (outermost) entry: if the current stack pointer is below a preferred high-water target (i.e. the stack is already low / getting deep), copy the used portion of page-1 (from the current SP up to the target, capped at the page-1 floor) into a reserved bank-$E1 save area, record the original SP, and set the SP to the preferred high target (giving a fresh ~full page to nest into). On nested entries (count > 1): do nothing (the stack was already relocated). On EXIT: decrement the count; on the outermost exit, if a relocation happened, restore the SP to the original value and copy the saved bytes back. The return address is preserved across the SP switch (held in a fixed variable) since the act of switching stacks would otherwise lose it.

The whole save/restore runs under the subsystem critical section (forbid/permit) and forces the subsystem data bank so the bank-$E1 save area and the nesting variables are addressable; it is bracketed so other interrupts cannot relocate concurrently.

A companion RANGE-SAVE (savezp/restorezp) saves an arbitrary span of memory (typically zero page) onto the relocated save stack, with a subtle twist: because the direct-page register itself may have been moved, the save treats the range as RELATIVE to the D register, and offers an E1-mode variant (for bank-$E1 ranges) vs a DP-mode variant, selected by a flag (the V bit) -- one routine, two addressing modes.

## DATA MODEL
- the nesting count (stksaveflag): 0 = not entered, 1 = outermost, >1 = nested.
- the original SP (oldstack), the count of bytes saved (lentosave), the preserved return address (stretaddr).
- the reserved bank-$E1 save area (ourstacksave) sized for [floor .. topstack].
- the preferred high-water SP target (topstack) and the page-1 floor.
- saved registers (a/x/y/bank/processor-state) so the routine is transparent to its caller.

## INVARIANTS
- ONLY THE OUTERMOST ENTRY RELOCATES: the nesting count gates the copy; a nested entry must NOT re-copy (it would clobber the relocated stack). The matching outermost exit restores. The count is the in/out balance.
- RELOCATE ONLY WHEN ALREADY DEEP: if the SP is still above the preferred target on the outermost entry, NO copy is done (oldstack=0 sentinel) -- the stack has room; relocation is paid for only when needed.
- THE RETURN ADDRESS SURVIVES THE SP SWITCH: switching the stack pointer abandons the current return frame; the routine pulls the return address into a fixed variable (stretaddr) before the switch and pushes it on the new stack after. Forgetting this returns to garbage.
- THE SAVE/RESTORE IS REGISTER-TRANSPARENT: a/x/y/bank/state are saved and restored so the relocation is invisible to the routine that called it (it just gets more stack).
- THE COPY IS CAPPED AT THE PAGE FLOOR: only [SP .. target] within page 1 is saved (capped if the SP is below the page-1/floor boundary), bounding the copy.
- RANGE-SAVE IS D-RELATIVE WITH A MODE FLAG: the companion ZP range save treats addresses as D-register-relative (because DP itself moved) and selects DP-bank vs E1-bank addressing by a flag -- one routine, two modes, balanced on every path.
- ALL UNDER THE CRITICAL SECTION + KNOWN BANK: the relocation brackets forbid/permit and forces the subsystem data bank so the save area + nesting vars are reachable and no concurrent relocation races.

## EVIDENCE
stacksave (atp_includes.aii): `inc stksaveflag/lda stksaveflag/dec a/bne stackok` (only outermost proceeds), `tsc/cmp #topstack/bcc stackswap` else `stz oldstack`; stackswap: `sta oldstack`, `lda #topstack/sbc oldstack` (bytes to save, capped at `#topstack-$100`), `ldx oldstack/ldy #ourstacksave/mvn $00,$e1e1e1`, `lda #topstack/tcs`; the return address is held in stretaddr across the swap. stackrestore: `dec stksaveflag/bne stackok`, `lda oldstack/beq stackok/tcs`, `ldx #ourstacksave/lda lentosave/mvn $e1e1e1,$00`. savee1/savezp: `sep #vbit+cbit` (E1) vs `clv` (DP) then a shared saveit that `mvn $00,databank` or `mvn databank,databank` by the V bit; restoree1/restorezp mirror.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
