# prim.system.prefix_save_restore — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.prefix_save_restore`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
SAVE (getPfx): NewHandle a buffer (try 256), GetPrefixGS(num) into it; if it returns buffer-too-small ($4F), read the needed length from the returned length word, SetHandleSize to (len+4) (unlock-resize-relock), and RETRY (the grow-on-$4F loop); on success SetHandleSize to the exact returned length. Return the stored-prefix handle. RESTORE (setPfx): point the SetPrefixGS buffer at the stored string (length word at the right offset) and SetPrefixGS(num) it back; DisposeHandle the saved buffer. doInit saves prefix-0 and prefix-8; doClose restores both (and DeleteID the transient owner ID). The pair is symmetric: after the bracket the prefix register is bit-identical to before.

## DATA MODEL
saved handle = a class-1 prefix string (length word + chars), sized exactly; parmBlock{pCount=2, prefixNum, bufPtr}. The $4F (buffer too small) retry uses the returned length+4 (allow for length words).

## INVARIANTS
- SYMMETRY: the prefix after the bracket == before (save then restore, same number). [channel: side-effect (revert-residue == 0)]
- GROW-ON-$4F: a too-small buffer is not an error -- read the needed length, grow, RETRY; only a different error aborts. [channel: errcode-value (only $4F triggers grow)]
- EXACT FINAL SIZE: after a successful get the handle is shrunk to the exact prefix length (no slack carried into the restore). [channel: record-layout]
- LOCK DISCIPLINE: the handle is unlocked before SetHandleSize and relocked after (the MM resize-while-locked rule). [channel: side-effect]

## EVIDENCE
getPfx.aii: NewHandle 256; _GetPrefixGS parmBlock; cmp #$4f beq grow_buf; grow_buf reads [tmpPtr]+2 length, adc #4, unlock(and #$7FFF)/SetHandleSize/relock(ora #$8000), try_again; got_prefix shrinks to exact. setPfx: SetPrefixGS from stored handle; doInit getPfx 0 + 8; doClose setPfx 8 then 0 + DisposeHandle + DeleteID.

## PROVENANCE
Greg Branche / Darryl Lovato. occ. 1 (NEW; the GS/OS prefix save/restore bracket + the $4F grow-retry).
