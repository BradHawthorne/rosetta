# prim.io.auto_request_sense -- CANONICAL SPEC (the transport-error -> recursive canned-diagnostic -> rich-error contract)

**CANONICAL PRIMITIVE:** `prim.io.auto_request_sense`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of the GS/OS 6.0.1 SCSI Manager scsim_io error path. Owned-redrawn.
> When a transport transaction fails, the manager AUTOMATICALLY issues a canned diagnostic command (SCSI
> REQUEST SENSE) to the SAME target to harvest WHY it failed, by RE-DISPATCHING ITSELF under a re-entry
> guard, then folds the diagnostic outcome into a rich two-level error code returned to the caller.

## ALGORITHM (language-neutral, owned-redrawn)

After a transaction completes, the manager inspects the transport status byte. If it is non-zero (target reported a failure) AND auto-sense is enabled for the call (the caller supplied a non-null auto-sense buffer pointer in its parameter list):
1. RE-ENTRY GUARD: an `asense_flag` distinguishes a normal call from the recursive sense call. On a normal failing call the flag is 0; the manager DECREMENTS it (now -1 = sense-in-progress) before recursing. When control re-enters the io handler with the flag set, the error path takes the SHORTER branch (do not recurse again -- a sense call that itself fails is terminal).
2. SAVE the failing call's context: push the transport status byte, push the original parameter-list pointer.
3. BUILD the canned diagnostic on the SAME target: copy the failing call's device-ID and slot into the canned REQUEST SENSE parameter list; point its data-chaining buffer at the caller's auto-sense buffer; set the requested byte count (256 max) into BOTH the SCSI command-packet count field (byte) and the data-chaining count field (word).
4. CLEAR the target's busy bit (the SDR is busy from the failed call; the sense call needs it free) -- a documented change-for-the-disconnect-case.
5. install the sense parameter list as the active call and RECURSE into the io handler.
6. on return: restore the original parameter-list pointer and the saved status. Build the RICH ERROR: if the sense call itself failed, set bit-7 (sense-failed) of the saved status. OR-in the manager's error base ($FE00) so the result is unambiguously an error. This rich code OVERRIDES any other error. Reset the asense_flag.
7. finally, if a completion vector exists, call it (async completion); decrement the busy-SDR count; clear the SDR busy bit; return the error.

## DATA MODEL

- `asense_flag:W` -- the re-entry guard (0 = normal, -1 = sense-in-progress).
- the canned diagnostic parameter list (sense_plist): `{slot, id, version, flags, timeout, completion, cmd-ptr, data-chain-ptr, byte-count, autosense-ptr, msg-ptr, reserved}` with the command packet `{$03 (REQUEST SENSE), lun, 0, 0, count-byte, control}` and a data-chaining struct `{buffer, count, addr-add, save-ptr}`.
- the rich error: `scsi_man_err ($FE00) | (sense-failed ? $0080 : 0) | original-status`.
- the caller's parameter list carries `plst_autos_ptr` (a long): null = auto-sense disabled; non-null = the buffer to harvest sense data into.

## INVARIANTS

- the recursion is bounded to depth 1 by the asense_flag: a REQUEST SENSE that itself fails does NOT trigger another sense (the guard branch). No unbounded recursion.
- auto-sense fires ONLY when the caller opted in (non-null auto-sense pointer) AND the transaction failed (non-zero status). A clean call never issues a sense.
- the sense is issued on the SAME target (device-ID + slot copied from the failing call), never a different device.
- the SDR busy bit is cleared before the recursion and re-cleared on final exit -- the target is not left marked-busy by a failed-then-sensed call.
- the rich error is two-level: the manager error base | a sense-failed bit | the original target status -- so the caller learns BOTH that the op failed AND (via the harvested buffer) why. The rich code overrides any other pending error_stat.
- the original parameter-list pointer is saved and restored around the recursion -- the caller's call block is intact after the sense.

## EVIDENCE

scsim_io `error`: `lda |asense_flag / beq @75` (the guard: returning-from-sense vs normal). `@75 lda |scsi_status / beq statok` (only on failure). `ldy #plst_autos_ptr / lda [plist_ptr],y / ora [plist_ptr],y+2 / beq @100` (opt-in check). `lda |scsi_status / pha` + `get_plist / phy / phx` (save). `lda <dev_id / sta |senseid`, `lda <slot_no / sta |sense_slot`, the sensebstruc copy from plst_autos_ptr, `lda #$00FF / sta |sensecnt0 / sta |sensecnt1` (count to both fields), `ldx #sense_plist / set_plist`. `dec |asense_flag` (guard set), `and #sdr_attrb_busy--$FFFF` (clear busy), `jsr scsim_io` (RECURSE). `plx / ply / set_plist` (restore), `cmp #$0001 / pla / bcc @100 / ora #$0080` (sense-failed bit), `ora #scsi_man_err / sta |error_stat / stz |asense_flag`. sense_plist: `sense_cmd dc.b $03` (REQUEST SENSE), timeout $0010 (16s).

## PROVENANCE

GAA (SCSI Manager 1988; auto-sensing added 12-12-88). (C) Apple 1988-93. occ. 1 (this piece). MODE-S; no Apple code copied.

## IMPL (LAYER 2)

spec-only first (the contract is the value; the impl is a transport-error wrapper filled on demand). When filled: a `c`/asm wrapper around a transport dispatch -- post-call, test status; if failed+opted-in, build-canned-diagnostic + recurse-under-guard + enrich-error. Tests: a failing call with auto-sense enabled issues exactly ONE recursive sense on the same target; a failing sense sets bit-7; a clean call never recurses; the caller's plist survives.
