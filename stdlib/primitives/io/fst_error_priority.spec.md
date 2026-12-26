# prim.io.fst_error_priority — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.fst_error_priority`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Two cooperating error-encoding idioms used to report the right error to the caller (SCM): (1) INTERNAL CLASS BAND — routines that detect disk-structure corruption return error codes whose HIGH byte encodes a CLASS ($Cxx51 'bad B-tree structure' family, $Cxx6A 'internal B-tree logic' family). These rich codes flow up through the call body; at the FST exit (error_exit in app_entry), a B-tree error is detected by `and #$C000; cmp #$C000` and the high byte is MASKED OFF (`and #$00ff`) so SCM sees only the standardized low-byte GS/OS error. (2) ERROR PRIORITY — a single call can encounter several errors as it unwinds (e.g. the operation failed AND the cleanup failed); the FST keeps an error_priority byte and, at exit, `ora error_priority` stuffs the priority into the (now-cleared) high byte so the dispatcher reports the highest-priority error rather than the last-written one. The net effect: internal code is free to use a rich, self-classifying error space, while the caller always receives a clean, prioritized, standard error code.

## DATA MODEL
Error code = 16-bit. Internal B-tree band: high byte $C1/$C2/$C3 (structure) or $C4..$CB (logic), low byte $51 or $6A selecting the family. error_priority = a per-call byte (FST-local) holding the priority of the most-important error seen. Exit transform: if (err & $C000)==$C000 then err = (err & $00FF) | error_priority.

## INVARIANTS
- The high-byte class band MUST be masked before SCM sees it — SCM's error table only knows the standard low-byte codes; a leaked $Cxxx code is an unknown error to the caller.
- error_priority MUST be initialized per call (setup_call clears it) and only ever RAISED (never lowered) as the call unwinds, so the reported error is the most significant.
- The $C000 detection MUST be exact (`and #$C000; cmp #$C000`) — a code that merely has bit15 set but not bit14 is NOT a B-tree error and must not be masked.
- FATAL B-tree errors (bt_bad_rotate/stack over-underflow = $006A high-byte-zero) bypass this and go to sys_death — they are unrecoverable, not reportable.

## EVIDENCE
hfs.fst.main app_entry error_exit (~2060): `tax; and #$C000; cmp #$C000; bne @0` (detect), `txa; and #$00ff; tax` (mask), `txa; ora error_priority; sec; jml sys_exit` (prioritize). equ documents the bands: 'The high byte of the error code is masked off before the error is reported to SCM' on the bt_bad_node ($C151) ... bt_unknown_type ($CB6A) block, and the fatal $006A trio 'reported through sys_death'. error_priority is referenced in the setup_call output list and the app_entry exit.

## PROVENANCE
GS/OS 6.0.1 HFS FST app_entry error handling + B-tree error bands (Cheryl Ewy; Mark S. Day 'Added error priority handling') (occ. 1)

## SIGNATURE
internal errors carry meaning in the HIGH byte: B-tree disk-structure errors $Cn51 / $Cn6A where the high nibble $C + a class digit; on exit `and #$C000; cmp #$C000` detects a B-tree error, masks `and #$00ff` to the SCM-visible code; then `ora error_priority` stuffs a per-call error-priority into the high byte so SCM reports the MOST IMPORTANT of several errors that occurred
