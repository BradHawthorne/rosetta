# prim.io.buffered_block_wipe — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.buffered_block_wipe`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.buffered_block_wipe -- CANONICAL SPEC (the memory-budget-sized striped device block-zeroer)

**CANONICAL PRIMITIVE:** `prim.io.buffered_block_wipe`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 Advanced Disk Utility DoDeviceZero. Owned-redrawn.
> Zero (or fill) every block of a device using a SINGLE reusable fill buffer sized to the largest block of
> memory currently allocatable: compact memory, take the largest free block as the buffer (capped at the
> device size), fill it once, then WRITE it repeatedly with an advancing start block until the whole device
> is covered -- a memory-budget-driven striped wipe. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

1. determine the blocks-to-zero: the whole device (D_Info totalBlocks) for a full zero, OR just the first min(8, total) blocks for a fast 'kill the old format' wipe.
2. SIZE the buffer to memory: CompactMem, then MaxBlock / 1024 = the largest allocatable block expressed in 512-byte disk blocks; if that exceeds the blocks-to-zero, shrink it to exactly the blocks-to-zero (never allocate more than needed).
3. allocate the buffer (handleSize x 512 bytes) and FILL it once with the fill value (the assembly fill loop -- here a constant, e.g. 0 or 'BH').
4. floppy spin-up: if the device is a floppy (devID 0 or $14), write the buffer once at block 0 first (to start the drive motor), tolerating the end-of-media error.
5. STRIPED WRITE LOOP: counter = 0; repeat { writeBlks = min(blocksToZero - counter, bufferBlocks); WRITE writeBlks blocks (the buffer) at startBlock = counter; counter += writeBlks } until counter == blocksToZero.
6. on any write error mid-loop: dispose the buffer, report, and (for a full zero) dim the Erase button (the format is now destroyed) and bail.
7. dispose the buffer; report success.

## DATA MODEL

- the fill buffer: one handle, handleSize x 512 bytes, sized to min(largest-allocatable-block, device-size).
- the GS/OS WRITE param block (devNum, buffer ptr, reqCount = writeBlks x 512, startBlk, blkSize 512).
- the progress counter (blocks written so far) + blocksToZero (the target).

## INVARIANTS

- the buffer is sized to the LARGEST currently-allocatable block (after a compaction), not a fixed size -- a big device with little free memory simply uses more passes; a small target uses a smaller buffer (never over-allocate).
- the buffer is filled ONCE and reused for every stripe -- the fill cost is paid once, the write cost scales with the device.
- each stripe writes min(remaining, bufferBlocks) so the LAST stripe is short (the device size need not be a buffer multiple).
- the floppy spin-up pre-write tolerates the end-of-media error (it is a motor-start side effect, not real I/O) -- a non-floppy skips it.
- a mid-loop write error destroys the format -> the tool dims the Erase action (the device is no longer formatted) -- the failure is surfaced as a state change, not just an error.
- the 8-block fast path (kill-old-format) is the same engine with blocksToZero clamped to 8 -- one code path serves both wipe and pre-format-clear.

## EVIDENCE

The Advanced Disk Utility `DoDeviceZero`: the `if (totalBlocks < 8) ... else BlocksToZero := 8` fast path, `compactmem / avail := maxblock div 1024` (the budget), `if avail > BlocksToZero then handleSize := BlocksToZero` (the cap), `H := NewHandle(handlesize * 512)` + `ClearBuf(ORD4(l), handleSize * 512, $4842)` (fill once), the floppy `if (devid = 0) or (devid = $14)` spin-up write tolerating `err = $2E`, the `REPEAT ... writeBlks := BlocksToZero - counter; IF writeBlks > handleSize THEN writeBlks := handleSize; ... startBlk := counter; ... counter := counter + writeBlks UNTIL (counter = BlocksToZero)` striped loop, the error path `TurnOff(EraseButton)`.

## PROVENANCE

GS/OS 6.0.1 Advanced Disk Utility (Darryl Lovato 1988; the ClearBuf call Monte Benaresh 11/90). (C) Apple 1987-92. occ. 1. No Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a `wipe_device(devNum, value, blocks)` that compacts + sizes a buffer to the largest free block, fills it once, and stripe-writes it across the device (with the floppy spin-up + the 8-block fast path). A disk tool re-uses the memory-budget-sized bulk-write.
