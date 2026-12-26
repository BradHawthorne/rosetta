# prim.io.deferred_result_latch -- CANONICAL SPEC (the latched rich-result / get-last-error block)

**CANONICAL PRIMITIVE:** `prim.io.deferred_result_latch`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 SCSI driver result handling. Owned-redrawn.
> An operation cannot return more than an error code in a register, but it has RICH diagnostics. It LATCHES
> them (error, status, sense key, info bytes, request length, additional sense code) into a static block as a
> side effect; a separate Get-Last-Result call reads them back on demand -- the errno / GetLastError idiom.
> No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The driver keeps a static, contiguous LAST-RESULT block: `{ec:W, id:W, stat:W, skey:W, info:L, rqlen:W, scode:W}` (the labels are kept adjacent on purpose -- 'DO NOT SEPARATE'). On EVERY device command:
1. at entry, clear the block (the new command's result starts fresh) AND record the device id -- EXCEPT a Get-Last-Result status call (code $0005), which must NOT clear the very data it is fetching (a self-read carve-out).
2. before the transport call, mark the auto-sense buffer with a $FFFF TRASH sentinel (so the driver can tell whether the target actually returned sense data).
3. after the call: latch the returned status; if the auto-sense buffer is no longer all-$FFFF, the target returned sense data -> extract the sense key, info bytes, additional-sense length (+8), and additional-sense code into the latch block (the rich diagnostics).
4. the Get-Last-Result accessor (a status sub-call) copies the latched block out to the caller -- the only way to retrieve the rich result of the previous operation.

## DATA MODEL

- the last-result block: `{lst_rslt_ec, lst_rslt_id, lst_rslt_stat, lst_rslt_skey, lst_rslt_info:L, lst_rslt_rqlen, lst_rslt_scode}` -- adjacent static words (copied out as a unit).
- the auto-sense buffer + its $FFFF trash sentinel (sense-returned detector).
- the Request-Sense record layout (error_code/sense_key/info_bytes/addnl_sens_len/addnl_sens_code) the harvest reads.

## INVARIANTS

- the latch is cleared at the START of each command so a stale result never leaks into a new operation -- EXCEPT the Get-Last-Result call itself (the self-read carve-out: clearing would destroy the value being fetched).
- the $FFFF trash sentinel distinguishes 'target returned sense data' from 'no sense' -- the harvest only runs when real sense data is present.
- the latched fields are the RICH result (sense key, info bytes, additional sense code) -- strictly more than the register error code, retrievable only via the deferred accessor.
- the result labels are kept contiguous so the accessor copies them as one block (a layout invariant, commented 'DO NOT SEPARATE').
- additional-sense length is normalized (+8 for the fixed header) at harvest.

## EVIDENCE

SCSI Main Driver: the `stz |lst_rslt_*` clear at main_drvr entry; the drvr_main `cmp #cmd_status*2 / lda <stat_code / cmp #$0005 / beq @dont_clear` self-read carve-out; the `lda #$ffff / sta |auto_sense_data` trash mark before issue_cmd; the post-call `lda |auto_sense_data / and +2 / cmp #$ffff / beq @no_sense` sentinel test then the `rqst_sens.sense_key / info_bytes / addnl_sens_len +8 / addnl_sens_code` extraction. SCSI Filter status g_last_rslt copies the block out. The lst_rslt_* EXPORT block with the 'DO NOT SEPARATE THESE LABLES' comment.

## PROVENANCE

GS/OS 6.0.1 SCSI driver (Matt Gulick 1988). (C) Apple 1988-93. occ. 1; cross-piece occ. = likely the block drivers. No Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a `{clear-on-entry-except-self-read, trash-sentinel-then-harvest, copy-out-accessor}` last-result block. A device surface re-exposes a get-last-error with rich diagnostics (the result block layout is the contract a Get-Last-Result caller depends on).
