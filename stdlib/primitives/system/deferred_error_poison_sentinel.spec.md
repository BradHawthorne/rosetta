# prim.system.deferred_error_poison_sentinel — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.deferred_error_poison_sentinel`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 QuickDraw Auxiliary — picture recording). No Apple code copied.
> ROLE: The fail-late error protocol for a fire-and-forget accumulation. QuickDraw picture recording routes each application draw call (DrawRect / LineTo / DrawText…) through the PutPictStuff hook into the recorder — and those draw calls have NO way to return an error to the app. So when a recording step fails partway through building the picture, the recorder cannot report it synchronously. Instead it POISONS the half-built object with a two-part sentinel — it force-closes the picture handle down to a 10-byte "no good" stub AND stamps `$FFFFFFFF` into the GrafPort's `picSave` field — then defers the actual error to ClosePicture, the lifecycle terminator that CAN return one. The poison is STICKY: every later draw call sees `$FFFF` in the save-field high word and short-circuits, so no further garbage accretes onto the dead picture, and ClosePicture reaps the sentinel into `pictureError`.

## ALGORITHM
While a picture is open the QD `PutPictStuff` hook (`FakePutPictStuff`) loads the port's `picSave` handle into `Temp`; a nil handle means recording is inactive (no-op, set NoPictRecord and return). A non-nil handle jumps into `SaveSomething` with the draw-noun.

`SaveSomething` first runs the STICKY re-entry guard: at `pen_ok` it tests the handle high word — if `Temp+2 == $FFFF` the picture is already poisoned, so it returns `pictureError` (carry set) without touching anything. Otherwise it derefs the picture handle, calls `UpdateStateRec` (which diffs the live GrafPort against the saved state record and appends opcodes for any deltas), then dispatches the real draw opcode via `wOpTable`.

On ANY error along that path — `UpdateStateRec` returns carry set (`bcc AllIsWell` falls through to `AnError`), or a `wOpTable` op returns carry set (`bra AnError`) — the poison is applied: (1) push the error code; (2) reload the `picSave` handle into `Temp`; (3) `lda #$FFFF / jsr CloseItOut` — CloseItOut with a NON-ZERO "abnormal" flag sets the picture handle's size to 10 (header only = "no good") and disposes the clip region + the state record; (4) write the sentinel `$FFFFFFFF` into the port's `o_PicSave` field (both words); (5) restore the error code and return carry set.

Later, `ClosePicture` (`iClosePicture`) reads `o_PicSave` into `Temp`; `ora / beq NothingToClose` handles the nil case. Then `lda Temp+2 / cmp #$FFFF / beq CannotClose` DETECTS the poison: it SKIPS the normal `lda #0 / jsr CloseItOut` (carry-checked) close and falls to `CannotClose`, which simply clears the port's `picSave` to 0. A final `lda Temp+2 / cmp #$FFFF / bne @LooksOK / ldx #PictureError` returns the deferred error to the caller. A clean picture (high word = a real bank byte, never `$FFFF`) instead takes the normal close and returns 0.

`CloseItOut(flag)` is the shared close-out: flag 0 → set the picture handle size to the real `o_PicIndex` length; flag non-zero → set it to the constant 10. Both then DisposeRgn(`o_PicClipRgn`) and DisposeHandle(the state record).

## DATA MODEL
- `GrafPort.picSave` (`o_PicSave`, a 4-byte handle field at `o_BGColor+2`): the recording anchor AND the poison slot — a tri-state discriminated by cheap tests: `0` = not recording, a real 24-bit handle = recording live, `$FFFFFFFF` = poisoned.
- `PicSaveRec` (`PicSaveRecSize` bytes, per `pic.equs`): the picture state record. Key fields — `o_ThePic` (handle to the growing picture), `o_PicMax` (allocated size), `o_PicIndex` (next-free byte / real content length, initialized to 10), `o_PicClipRgn` (region handle) — followed by a snapshot of the GrafPort draw state (origin, patterns, font/text state, fg/bg color, pen, theRect / ovSize / arcRot) that `UpdateStateRec` diffs against.
- the picture handle itself: word 0 = size; starts at 10 (`o_PicData` = header + frame only). CloseItOut writes either `o_PicIndex` (real size) or the constant 10 into that word.
- sentinel constants: `$FFFFFFFF` in `picSave` = the deferred-error poison; handle-size 10 = the "no good" empty-picture marker; `pictureError` ($1212) = the deferred error code (`picAlreadyOpen` = $1211 is the sibling OpenPicture guard).

## INVARIANTS
- TWO-PART STICKY POISON = A DEAD OBJECT. On a partial-build failure the recorder BOTH truncates the picture handle to the 10-byte "no good" stub (CloseItOut abnormal flag) AND stamps `$FFFFFFFF` into the port's `picSave` field; from that instant the picture is dead and cannot be revived by further drawing. [channel: side-effect (object + port state)]
- THE ERROR SURFACES AT THE LIFECYCLE TERMINATOR, NOT AT THE FAILING CALL. Drawing calls cannot return an error to the app; ClosePicture can. ClosePicture tests `picSave` high word `== $FFFF` and returns `pictureError` THEN (in place of a normal close), so a failure latched at draw time is reported exactly once, at close time. [channel: output (deferred errcode)]
- POISON SHORT-CIRCUITS EVERY SUBSEQUENT DRAW. Once poisoned, `SaveSomething`'s `pen_ok` guard (`Temp+2 == $FFFF`) returns `pictureError` immediately on every later drawing call, so no further opcodes accrete onto the dead picture and the state record is not re-touched. [channel: internal]
- THE PORT IS ALWAYS LEFT NOT-RECORDING AFTER CLOSE. Both ClosePicture paths (poison → `CannotClose`, and normal → `CloseItOut`) zero the port's `picSave` field before returning, so whether the picture died or closed cleanly the port ends in a consistent idle state. [channel: side-effect (port state)]
- THE THREE STATES ARE DISTINGUISHABLE WITHOUT AN EXTRA FLAG. A live `picSave` is a real 24-bit handle whose high word is a bank byte (never `$FFFF`); nil is `0`; poison is `$FFFFFFFF`. `ora` (nil vs set) plus a high-word `cmp #$FFFF` (poison vs live) separate all three in-band — no side flag or count is spent. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
QDAux `pics.asm`, source-line-verified by LABEL:
- `SaveSomething` PROC: the sticky re-entry guard at `pen_ok` (`lda #$FFFF / cmp Temp+2 / bne LooksOK` → `lda #PictureError / bra QuickExit`); the failure entry via `jsl UpdateStateRec / bcc AllIsWell` and per-op `bcc Done / bra AnError` (through `wOpTable`); the poison at `AnError` = `lda #$FFFF / jsr CloseItOut` (abnormal flag) then `ldy #o_PicSave / lda #$FFFF / sta [PortRef],y` on both words.
- `CloseItOut` (the shared body reached via `ENTRY CloseItOut` in `iClosePicture`): flag on stack; non-zero → `PushLong #10` (the "picture is no good" size, per its own header comment); zero → `NormalClose` reads `o_PicIndex+2/o_PicIndex` for the real size; `_SetHandleSize` on `o_ThePic`, `_DisposeRgn` on `o_PicClipRgn`, `_DisposeHandle` on the state record.
- `iClosePicture` PROC: `ldy #o_PicSave` → `Temp`, `ora TEMP / beq NothingToClose`; `lda Temp+2 / cmp #$FFFF / beq CannotClose` (poison detect, skips the `lda #0 / jsr CloseItOut` normal close); `CannotClose` clears `o_PicSave` to 0; `@RgnANotSet: lda Temp+2 / cmp #$FFFF / bne @LooksOK / ldx #PictureError / bra ReturnError` returns the deferred error.
- `iOpenPicture` PROC (context / data model): allocates the picture handle + the `PicSaveRec`, stores the record handle in `o_PicSave`, inits `o_ThePic` / `o_PicIndex` (=10) / `o_PicMax` / `o_PicClipRgn` + the full state snapshot.
- File-header changelog (`pics.asm`, "18 May 89  Steven Glass"): states the design intent verbatim in spirit — SaveSomething was changed to close out the picture and replace picsave with FFFFFFFF on error so an error can be returned at close-picture time, where the FFFF is looked for.
- `FakePutPictStuff` / `iPutPictStuff` (`qdaux.asm`): the QD hook loads `o_PicSave` into `Temp`, `ora Temp / bne DoTheWork` gate, `jml SaveSomething`.
- Equates: `pictureError equ $1212`, `picAlreadyOpen equ $1211` (`QDAuxEquates.asm`); `o_PicSave equ o_BGColor+2` (`qd.data.asm`); `o_ThePic / o_PicMax / o_PicIndex / o_PicClipRgn / PicSaveRecSize` (`pic.equs`).
(Recovered by the PASS-2 Toolbox DEPTH re-walk; label-cited, source-verified.)

## PROVENANCE
GS/OS 6.0.1 QuickDraw Auxiliary (QDAux — picture recording; `pics.asm` + `qdaux.asm`). Apple 1988-92 (Steven E. Glass / Bennet Marks / Art Cabral; the deferred-poison design added 18 May 1989 by Steven Glass, per the file changelog). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `find_absent_byte` / `object_keyed_side_table` (sibling QD/QDAux system idioms), `self_removing_deferred_task` (another defer-until-safe mechanism), `inactive_service_mimic_error` (another graceful-degradation error idiom).
