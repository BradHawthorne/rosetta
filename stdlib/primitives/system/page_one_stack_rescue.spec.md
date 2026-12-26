# prim.system.page_one_stack_rescue — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.page_one_stack_rescue`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Protect an interrupt-time routine that needs real stack depth when it may be entered with the stack pointer already near the bottom of page one (overflow imminent). PRESERVE: read the current SP; if SP is NOT in the $01xx page, do nothing (set the rescue marker to 0 and return). If SP IS in page one (high byte == 1 -> the stack has descended into the danger zone), copy all 256 bytes of page one into a private static image, record the old SP (the rescue marker, made non-zero), then load SP with a safe high value ($01FF) so the routine runs with a full fresh page-one stack. RESTORE (carry-preserving): if the rescue marker is 0, do nothing. Else: pull the caller's intended return address aside, snapshot the processor status (so the carry verdict is kept), SEI to make the swap atomic, copy the private image back over page one, restore the old SP, re-push the saved P (restoring carry + interrupt-enable as they were), and re-push the return address -- so the caller resumes with its stack, its carry, and its interrupt state byte-identical, as if the rescue never happened.

## DATA MODEL
a private 256-byte stack image (stackImage); the rescue marker / saved old SP (theOldStackPtr, 0 = no rescue performed); a saved-P temporary (pRegister) to carry the flags across the restore. The danger test = (SP >> 8) == 1.

## INVARIANTS
- the rescue triggers ONLY when SP is in page one (the danger zone) -- a routine entered with a healthy high stack must NOT pay the 256-byte copy (the marker stays 0 and restore is a no-op)
- the FULL 256 bytes of page one are saved and restored (the whole stack page), because the rescued routine will overwrite it from $01FF down and the original contents below the old SP must come back intact
- the CARRY (the handler's accept/reject verdict) is preserved across the restore: the restore snapshots P, does the swap, and re-applies P -- a rescue that clobbered carry would corrupt the request-accepted signal the caller returns
- the restore is INTERRUPT-ATOMIC (SEI around the stack-image copy + SP reload), because an interrupt arriving mid-swap would run on a half-restored stack -- the saved interrupt-enable state is restored with P at the end
- the marker doubles as the saved old SP, so PRESERVE and RESTORE are coupled: RESTORE knows a rescue happened iff the marker is non-zero AND has the exact SP to put back

## EVIDENCE
ReqProc.aii PreserveTheStack: `stz theOldStackPtr / tsc / and #$ff00 / xba / dec a / bne @notPageOne` (the SP-in-page-one test), then `ldx #$fe / @keepStack lda >$000100,x / sta stackImage,x / dex dex / bpl` (the 256-byte save), `tsc / inc a inc a / sta theOldStackPtr` (record old SP+2), `plx / lda #$01ff / tcs / phx` (switch to safe stack). RestoreTheStack: `lda theOldStackPtr / beq @noFutzing`, `ply` (return addr aside), `php / php / pla / sta pRegister` (snapshot P), `sei`, the image copy-back `@restoreStack lda stackImage,x / sta >$000100,x`, `lda theOldStackPtr / tcs`, `lda pRegister / pha / plp / plp` (restore P incl carry+ints), `phy` (return addr back). The 27-Jan-92 'If a SysBeep happens while the stack is in the $01xx page, we are running out of space & going ka-boom' header is the rationale.

## PROVENANCE
GS/OS 6.0.1 Sound CDEV ReqProc.aii (PreserveTheStack/RestoreTheStack) -- David A. Lyons (DAL, 27-Jan-92, 2.0b16 for 6.0d66). (C) Apple 1992. occ.1. Sibling of reentrant_dp_save (preserve a different working-set region across a re-entrant/IRQ context). Broadly relevant: any peripheral-card IRQ handler that may fire with a near-overflowed host stack needs exactly this rescue-to-a-safe-stack discipline.
