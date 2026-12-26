# prim.io.script_append_resize — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.script_append_resize`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.script_append_resize - CANONICAL SPEC (in-place grow-and-append into a terminator-delimited handle stream)

**CANONICAL PRIMITIVE:** prim.io.script_append_resize
**TAGS:** {level: kernel, form: asm}  DOMAIN: io/

> Owned-redrawn study of the GS/OS 6.0.1 Installer AmendScript/DeleteField/GetScriptPtr. The handle-resize + record-append discipline that grows a doubly-terminated stream in place while preserving its terminator. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A stream lives in a Memory-Manager handle, terminated by a DOUBLED separator. To APPEND a fixed record:

1. Read the current handle size (GetHandleSize). UNLOCK the handle (so the resize can move it).
2. Compute the new size = oldSize + recordLen - 1 (the -1 because the appended record overwrites the FIRST of the two terminating separators, leaving one as the new terminator). Decrement-with-borrow across the bank byte.
3. SetHandleSize to the new size (errors => out-of-memory $0081). CompactMem (defragment now to reduce later fragmentation).
4. Re-LOCK + DEREFERENCE the handle (GetScriptPtr: set attrLocked, read the new pointer - the handle may have moved).
5. Compute the append point = newPointer + oldSize - 1 (the position of the overwritten first terminator). Copy the record bytes there (a backward block-move loop). The record's length-byte drives the count.

The symmetric DELETE (DeleteField) shifts the tail DOWN over a removed field (tracked against a stream-end marker), keeping the stream dense without reallocation.

## DATA MODEL

- the handle (resizable) + its locked dereferenced pointer; the doubled-separator terminator.
- the record to append: a length-prefixed FileSpec (its length-byte is the copy count).
- the stream-end marker (ReadBufEnd) used by DeleteField to size the down-shift.

## INVARIANTS

- the append overwrites exactly the FIRST of the two terminators; the stream stays doubly-terminated after (one terminator consumed, the record's own terminator is the new one).
- the handle is UNLOCKED before SetHandleSize (so the MM may relocate) and RE-LOCKED + re-dereferenced after (the pointer may have changed - never cache a pre-resize pointer).
- CompactMem is called after each grow (eager defragmentation to bound fragmentation across many appends).
- a resize failure is a clean out-of-memory abort ($0081); the stream is left valid (no partial append).
- DeleteField's down-shift preserves stream density without reallocation.

## EVIDENCE

Install.asm AmendScript: GetHandleSize then HUnlock; the newSize = handleSize + recordLen, then the cpx #0/dec-a/dex 'knock off one tilde'; SetHandleSize (+ the $0081 OOM); CompactMem; jsr GetScriptPtr (re-lock+deref); the append-point = ptr + oldSize - 1 ('delete the second tilde'); AppendLoop's [src],y -> [dst],y backward copy driven by the length-byte. GetScriptPtr: the null-handle guard, the ora #attrLocked lock, the deref. DeleteField: the down-shift against ReadBufEnd.

## PROVENANCE

GS/OS 6.0.1 Installer AmendScript - Ron Lichty. (C) Apple 1987-1993. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) - asm on demand

asm: a kernel {GetHandleSize, HUnlock, SetHandleSize(+len-1), CompactMem, relock+deref, backward-copy-at-end-1}. Composes blockmove. A manifest amender reuses the {grow-by-len-1, overwrite-first-terminator, never-cache-pre-resize-ptr} discipline.
