# prim.hi.record_identity_validate — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.record_identity_validate`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 TextEdit Manager, standard call entry). No Apple code copied.
> ROLE: The robustness gate every TextEdit toolbox call runs before it will trust a caller-supplied opaque handle — a TWO-GATE class-identity check that proves the handle really is a TextEdit record and not some other manager's handle (or a stale/garbage one). Gate 1 is STRUCTURAL: the Memory-Manager block backing the handle must have been allocated at exactly the class's record size. Gate 2 is a SIGNATURE: a fixed field inside the record must hold the class's magic control-proc constant. A NULL handle is not an error — it means "the current target," fetched from the Control Manager and then validated identically. Only after both gates pass does the call lock the handle and set up its port; a failing handle is rejected with `teInvalidHandle` before anything mutates.

## ALGORITHM
`StandardEntry` runs at the top of every hardened TextEdit call, after `RealEntry` has set up the manager's direct page and stashed the caller's return address.

1. **NULL means "current target."** Read the 4-byte caller handle (`RecordHandle`); OR its two words. If non-zero, skip to gate 1. If zero (`@findTheCtrl`), push a long result space and call `_FindTargetCtl` (Control Manager) to obtain the currently targeted control's handle, store it back into `RecordHandle`, and on a carry error propagate that error via `QuickExit`.
2. **Gate 1 — structural size (`@checkThisHandle`).** Preload `teInvalidHandle`. Read the Memory-Manager handle descriptor's block-length field directly — `lda [RecordHandle],y` with `y = HandleRecord.length` (offset +8 into the MM handle record) — and `cmp #TERecord.RecordSize`. If the allocated block length is not exactly the TE record size, `QuickExit` with `teInvalidHandle`. No `_GetHandleSize` toolbox call is made; the length is read straight from the descriptor.
3. **Gate 2 — class signature.** `DerefRecordHandle` sets `RecordPtr` to the block base. Read `TERecord.CtrlProc` (the field documented "always $8500 0000") through `RecordPtr`: the low word must be `$0000` (`bne QuickExit`), then `iny/iny` and the high word must equal `TextEditControl>>16` (=`$8500`) (`cmp`/`bne QuickExit`). Together this asserts `CtrlProc == TextEditControl` ($8500_0000). Any mismatch exits with `teInvalidHandle`.
4. **Commit.** Only with both gates passed: `LockRecordHandle` (set the $8000 lock bit in the descriptor's attributes word at +4 and record the handle in `RecordInUse`), `SetupWindowPort`, re-push the saved return address, and `rts` into the real routine body. The matching teardown `StandardExit` runs `RestoreOriginalPort` + `UnlockRecordHandle` before `QuickExit`.

## DATA MODEL
- `RecordHandle` (direct page, 4 bytes): the caller-supplied opaque handle, or NULL → "current target."
- `HandleRecord` (the Memory-Manager descriptor a handle points at): `address` l (+0, the master pointer / block base), `attributes` w (+4, lock bit = $8000), `ownerID` w (+6), `length` l (+8, the allocated block size read by gate 1), `prevHandle` l (+12), `nextHandle` l (+16); `RecordSize` = +20.
- `TERecord` (the record the handle backs): opens with the generic control header — `CtrlNext`, `inPort`, `BoundsRect`, `CtrlFlag`/`CtrlHilite`, `LastErrorCode`, then `CtrlProc` l ("this is always $8500 0000"). `TERecord.RecordSize` is the exact allocation size gate 1 compares against.
- `TextEditControl` = `$8500_0000`: the class magic control-proc value. Written into `CtrlProc` at record creation (`defproc.aii` sets the high word to `TextEditControl>>16`) and asserted here at entry.
- Error: `teInvalidHandle` for either gate; the target-find error propagates via carry.

## INVARIANTS
- TWO INDEPENDENT GATES, BOTH REQUIRED: a handle is trusted only if its MM block length equals the class record size AND its `CtrlProc` field equals the class magic ($8500_0000). Neither test alone is sufficient — size catches wrong-sized allocations, the signature catches same-sized handles of a different class. [channel: input (handle) -> validation]
- NULL IS "CURRENT TARGET," NOT AN ERROR: a zero handle is substituted with the Control Manager's current target control (`_FindTargetCtl`) and then validated by the identical two gates; only a target-find failure short-circuits. [channel: side-effect (Control-Manager target lookup)]
- FAIL-CLOSED WITH teInvalidHandle: any gate miss exits early (`QuickExit`) returning `teInvalidHandle`, before the handle is locked or its record mutated; the record is never touched on rejection. [channel: output (error code)]
- SIZE READ FROM THE DESCRIPTOR, NOT VIA A TOOLBOX CALL: gate 1 reads `HandleRecord.length` (+8) directly through the handle, avoiding a `_GetHandleSize` round-trip. [channel: internal]
- VALIDATION PRECEDES LOCK/PORT-SETUP: `LockRecordHandle` (attributes-bit $8000 + `RecordInUse`) and `SetupWindowPort` happen only after both gates pass, so an invalid handle is never locked, marked in-use, or dereferenced beyond the two read-only signature reads. [channel: side-effect (lock + RecordInUse + port)]

## IMPROVEMENT
none

## EVIDENCE
`TextEdit/entry.aii` `StandardEntry` (label at the standard-call entry): `@findTheCtrl` (`PushLongSpace` + `_FindTargetCtl` on a NULL `RecordHandle`, error via `bcs QuickExit`); `@checkThisHandle` (`ldy #HandleRecord.length`; `lda [RecordHandle],y`; `cmp #TERecord.RecordSize`; `bne QuickExit` with `ldx #teInvalidHandle`); then `DerefRecordHandle`, `ldy #TERecord.CtrlProc`, `lda [RecordPtr],y` low-word `bne QuickExit`, `iny/iny`, `cmp #TextEditControl>>16`, `bne QuickExit`; commit via `LockRecordHandle` + `SetupWindowPort` + `rts`. Structures: `TextEdit/Tool.Records` `HandleRecord` (`address`+0 / `attributes`+4 / `ownerID`+6 / `length`+8 / `prevHandle`+12 / `nextHandle`+16 / `RecordSize`=20); `TextEdit/GlobalRecords` `TERecord` with `CtrlProc ds.l 1 ;this is always $8500 0000`. Signature written at creation: `TextEdit/defproc.aii` `lda #TextEditControl>>16 ;set the high word of the control proc`. Lock/unlock counterpart: `TextEdit/memory.aii` `LockRecordHandle`/`UnlockRecordHandle` (attributes bit $8000 at offset +4, `RecordInUse`) and `DerefRecordHandle`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; labels source-verified — the CR-terminated source was walked by label, not line number.)

## PROVENANCE
GS/OS 6.0.1 TextEdit Manager (`entry.aii`, `StandardEntry`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). The generic opaque-record class-identity gate (block-size + magic-proc signature) that guards TextEdit's standard toolbox entry; the same discipline recurs across the toolbox managers (a manager-specific `RecordSize` + a manager-specific control-proc magic). Cross-refs: `_FindTargetCtl` (Control-Manager current-target substitution for NULL), `LockRecordHandle`/`UnlockRecordHandle` (the lock bracket the validated record enters).
