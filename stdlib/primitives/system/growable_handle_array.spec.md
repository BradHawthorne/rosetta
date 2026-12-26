# prim.system.growable_handle_array - CANONICAL SPEC (GS/OS-leg, append-grow a relocatable record array)

TAGS: {level: structural, form: asm}  DOMAIN: system/
OWNED - NO APPLE CODE COPIED. Behavior + algorithm re-authored.

## ALGORITHM (language-neutral)
Maintain a variable-length array of fixed-size records (here 5-byte member records: {dataPtr:long, selectByte:byte}) inside a SINGLE Memory-Manager handle, appending one record at a time without copying the whole array:
  TO APPEND record N (count already in a counter):
  (1) UNLOCK the array handle (it must be movable to be resized).
  (2) GetHandleSize(arrayH) -> oldSize.
  (3) newSize = oldSize + recordStride; SetHandleSize(arrayH, newSize) (the Memory Mgr grows in place or relocates - the handle stays valid).
  (4) RE-LOCK the array handle.
  (5) PROPAGATE+CHECK errors from GetHandleSize / SetHandleSize / HLock; any error -> return carry-set (the array is unchanged-usable).
  (6) Allocate a SEPARATE handle for the record's variable payload (the file-name string: NewHandle(nameLen)).
  (7) Compute the new record's byte offset = N * recordStride (a constant-multiply index - here Times5).
  (8) Deref the (now-locked) array handle, add the offset -> a pointer to the new record slot; store the payload handle's DEREFERENCED pointer into the record's dataPtr field; zero the selectByte.
  (9) Copy the payload (the pascal-string name, length byte included) into the payload buffer.
The array is a CONTIGUOUS record vector (random-access by index*stride, the SortList/list-member consumer walks it); the payloads are SEPARATE handles referenced by pointer from each record.

## DATA MODEL
- arrayH: a Memory-Manager handle holding count * recordStride bytes.
- record (recordStride bytes): a payload-pointer (long) + flags (here a 1-byte selection flag). recordStride = 5 here (4 + 1).
- payload: a separately-allocated handle per record (the variable-length name), referenced by its dereferenced pointer stored in the record.
- the count is the caller's running list counter; index N is the append position.

## INVARIANTS
1. UNLOCK BEFORE RESIZE, RELOCK AFTER: the array handle must be unlocked across SetHandleSize (so the Memory Mgr may relocate it) and re-locked before the deref-and-store - a store into a still-unlocked / mid-relocation handle is a bug.
2. RESIZE ERRORS LEAVE THE ARRAY USABLE: if GetHandleSize/SetHandleSize/HLock fail, return carry-set WITHOUT having appended; the prior array is intact (the count is not yet bumped by this routine - the caller bumps it only on success).
3. STRIDE INDEX = COUNT * RECSIZE: the new record's offset is the (pre-increment) count times the constant record stride; the deref+add must use the RE-derefed (post-resize) base pointer, never a stale pre-resize pointer.
4. PAYLOAD BY POINTER, NOT INLINE: each record stores a POINTER (deref of a separate handle) to its variable payload, keeping the record fixed-size (so index*stride stays valid) - the payload handle's relocation is invisible because the pointer is re-derefed when used (or the payload handle is locked).
5. SELECTION FLAG ZEROED ON APPEND: a fresh record's flag byte starts cleared (not-selected); a later pre-pick sets it.

## EVIDENCE
- BumpMemRec: PushLong handle/_HUnlock -> _GetHandleSize -> add #MemRecSize -> _SetHandleSize -> _HLock with the GetHandleSize/SetHandleSize error pulls (plx/ply) and the cpx #0 / bne checks = invariants 1+2.
- the NewHandle(FPath+3 length+1) for the name + the deref-store of its pointer into [zp1] + the `ldy #4 / lda #0 / sta [zp1],y` selection-zero = invariants 4+5.
- Times5 (item# x 5 via _Multiply) + the AddIndex+base add = invariant 3 (the stride index).
- MemRecSize equ 5 (the {long ptr, byte sel} record).

## PROVENANCE
Tim Harrington (TGH) + Scott Kuechle (orig 1.0); Monte V. Stein (MVS); Brian Kowalski (BAK); Michael V. Stein; (C) Apple 1988-1992. MODE-S owned-redrawn. occ. 1.
