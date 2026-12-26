# prim.io.sector_size_adapter -- CANONICAL SPEC (the 532<->512 block adapter via a data-chaining descriptor)

**CANONICAL PRIMITIVE:** `prim.io.sector_size_adapter`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn study of the GS/OS 6.0.1 SCSI driver munge_532.
> Some disks are formatted with 532-byte blocks (512 data + 20 trailer). For a multi-block transfer the
> driver must skip the 20 trailer bytes between each block. It builds a TRANSPORT DATA-CHAINING descriptor
> that, per block, moves 512 bytes to/from the user buffer then 20 bytes to/from throwaway ROM, looping by
> the block count -- bridging the geometry mismatch at the transport layer. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Triggered only when the DIB's block size is 532 ($214) (check_532_rw forks here; otherwise the call goes straight to the normal command build).
1. require the request count to be a whole multiple of 512 ($FE00 mask) -> else a bad-count error.
2. compute the block count (request / 512).
3. ADJUST the transport request count UP by 20 bytes per block (block count x $14, computed as x16 + x4 via shifts) -- the transport must move the trailer bytes too.
4. build a DATA-CHAINING descriptor (a list of {bufferPtr, count, bufferAdvance, reserved} move commands the transport executes in order): command A = move 512 bytes to the USER buffer, advancing it 512; command B = move 20 bytes to a fixed THROWAWAY ROM address, NOT advancing the user buffer; then a LOOP command (block-count - 1) iterations back 2 commands; then DCStop.
5. swap the DIB's transfer pointer to point at this descriptor (saving the original), set the block size to 532 for the call, issue the normal command, then RESTORE the saved transfer pointer, block size, and request count.

The cost is honest: data chaining defeats caching and is slower (the spec comment says 'they can reformat their drive') -- the adapter is correctness-first, a compatibility bridge for an unusual format.

## DATA MODEL

- the data-chaining descriptor: a list of move commands `{bufferPtr:L, count:L, bufferAdvance:L, reserved:L}`, a loop command `{$FFFFFFFF, iterations:L, -2 (go back 2):L, reserved:L}`, and a DCStop terminator.
- the throwaway ROM address (a fixed location the 20 trailer bytes are dumped to / sourced from).
- the saved originals: DIB transfer pointer, block size, request count (restored after the call).

## INVARIANTS

- the adapter engages ONLY for 532-byte geometry; 512-byte devices bypass it entirely (no overhead on the common path).
- the request count must be a whole 512-multiple (single-block 532 I/O works without it; only MULTI-block needs the trailer-skip) -> non-multiple = bad-count.
- the transport count is inflated by exactly 20 bytes/block (the trailer the descriptor moves to throwaway).
- the descriptor advances the USER buffer only on the 512-byte data move, never on the 20-byte trailer move -- the user sees a contiguous 512-per-block stream.
- all DIB state borrowed for the call (transfer ptr, block size, request count) is RESTORED on exit, on both the success and error paths.
- the adapter is transparent to the caller: same inputs/outputs as a direct command, only slower.

## EVIDENCE

SCSI Driver Mgmt check_532_rw: `ldy #dib.blksize / lda [dib_ptr],y / cmp #$214 / beq @do_532` (the geometry fork). munge_532: the `and #$fe00 / cmp <rqst_cnt / beq @equal_512` 512-multiple gate, the block-count x$14 via `asl x4 ... asl x16 ... adc x4` (x20), the `@munger_DC` descriptor (`User_buff / $200 count / $200 advance` then `$00ff0600 ROM / $14 / 0 advance` then `$ffffffff / block_cnt / -2 / DCStop`), the transfer-ptr swap (`dib.trx_ptr` save/restore) + block-size swap + request-count save/restore around `jsr main_drvr`.

## PROVENANCE

GS/OS 6.0.1 SCSI driver (Matt Gulick 1988). (C) Apple 1988-93. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: an `adapt_block_geometry(dib, userBuf, count)` that, for a non-native block size, builds a per-block data-chaining descriptor (data move + trailer-skip move + loop) and brackets the transport call with state save/restore. A storage layer can re-use the transport data-chaining model to bridge any block-geometry mismatch. functional-own.
