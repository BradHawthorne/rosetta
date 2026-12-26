# prim.io.ring_buffer_queue -- CANONICAL SPEC (the interrupt-safe contiguous circular byte FIFO with hard/soft watermarks + a ZP-swap indirect access)

**CANONICAL PRIMITIVE:** prim.io.ring_buffer_queue
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Serial Firmware buffering engine (serialdrvr.aii EnQueue/DeQueue/QLength/QSpace/SetQueue/SwapQBZP). Owned-redrawn. A byte FIFO over a fixed contiguous buffer addressed by head/tail indices that wrap modulo the buffer length, made interrupt-safe (SEI around the head/tail update) and watermarked (a 'soft' near-full / near-empty signal at 1/4 / 3/4 thresholds drives flow control). No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A queue is the record {QBase:long, QBLen:word, QHead:word, QTail:word}. QBase points at a contiguous buffer of QBLen bytes; QHead is the read index, QTail the write index. There are FOUR such queues (in/out x 2 ports), selected by SetQueue (C = in/out, X = port -> Y = the queue's offset).

LENGTH (QLength) = (QTail - QHead) mod QBLen (if the subtract goes negative, add QBLen -- the wrap). SPACE (QSpace) = QBLen - QLength - 1 (the -1 keeps head==tail meaning EMPTY, never ambiguous with full).

ENQUEUE(byte, queue):
1. QSpace == 0 -> HARD overflow: return carry set, byte not stored.
2. else set the SOFT-overflow flag (V) if QLength >= QBLen/4 from full (i.e. < 1/4 space left) -- a 'getting full' warning the caller uses to throttle the source.
3. SEI (disable interrupts to prevent a head/tail race with the ISR).
4. SwapQBZP: temporarily move QBase into a zero-page pointer (saving the prior ZP into QBase) so the byte can be stored via `[zp],y` indirect; store byte at [QBase],QTail.
5. QTail := (QTail + 1); if QTail >= QBLen, QTail := 0 (the wrap). swap ZP back.
6. restore interrupts. return carry clear (+ V = soft-full).

DEQUEUE(queue):
1. QLength == 0 -> HARD underflow: carry clear, no byte.
2. set SOFT-underflow (V) if QLength < QBLen/4 (a 'getting empty' warning used to re-assert input flow).
3. SEI; SwapQBZP; load [QBase],QHead -> byte; QHead := (QHead+1) mod QBLen; swap back; restore. return carry set + the byte (+ V = soft-empty).

RESET (ResetQs): on first call after a reset/powerup (gated by a FIRSTTIME byte cleared on Open-Apple-reset), try to allocate a big buffer from the memory manager; on failure fall back to a small fixed $E1 buffer. Set QBase/QBLen for both in and out halves, then Flush both. Flush zeroes QHead+QTail.

## DATA MODEL

- the queue record: {QBase:long @0, top-half @2, QBLen:word @4, QHead:word @6, QTail:word @8} (10 bytes; the in/out pair is 20 bytes per port).
- the soft watermark thresholds: QBLen/4 (the 'shifts twice' LSR LSR).
- the ZP scratch pointer used by SwapQBZP for the indirect store/load.
- the FIRSTTIME[port] guard so ResetQs allocates only once per reset epoch.

## INVARIANTS

- EMPTY is QHead==QTail; FULL is QSpace==0 (= QLength==QBLen-1) -- the -1 in QSpace reserves one slot so empty and full are never confused (the canonical ring off-by-one).
- the head/tail update is done under SEI -- an interrupt that enqueues (ISR Rx) or dequeues (ISR Tx) MUST NOT interleave with a foreground head/tail mutation. The 'don't open an interrupt window until after the first enqueue try' note (MSER) is the load-bearing race fix.
- the SOFT thresholds (V at 1/4 full on enqueue, 1/4 empty on dequeue) are the FLOW-CONTROL trigger -- they are returned in V so the caller (ChgHS) asserts/deasserts handshake at the watermark, not at hard full/empty (back-pressure before loss).
- index wrap is `if idx >= QBLen then idx := 0` (modulo by compare-and-zero, since QBLen is arbitrary not a power of two).
- the buffer is accessed via a ZP indirect that is swapped in/out (SwapQBZP) so the firmware does not need a permanent ZP pointer -- it borrows ZP across the access and restores it (a re-entrancy-safe indirect).
- A,X,Y are preserved across EnQueue/DeQueue (the callers rely on it); the routines run in native 16-bit and restore 8-bit on exit.

## EVIDENCE

QLength: `lda QTail,y / sec / sbc QHead,y / bge ql3 / adc QBLen,y` (the wrap). QSpace: `jsr QLength / sec / sbc QBLen,y / eor #$FFFF` (= QBLen-len-1). EnQueue: QSpace bge enq2 else hard-overflow; `lda QBLen,y / lsr / lsr / cmp` the 1/4 soft test; php/sei; SwapQBZP; store [zp],y; `iny ... cmp QBLen,y / blt enq1 / lda #0` wrap; plp. DeQueue mirrors it. The MSER comment ('Don't open any interrupt window until after the first try') is the documented race invariant. ResetQs: the FIRSTTIME gate + GetBigBuf-or-fallback. SwapQBZP swaps QBase<->ZP (4 bytes).

## PROVENANCE

GS/OS 6.0.1 IIgs Serial Firmware (serialdrvr.aii Buffering Support) -- Michael Askins (MSA); Apple 1986 (the 10/7/86 BufAlloc stack fix). occ.1 (4 instances: in/out x 2 ports). MODE-S; no code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only first: a ring_buffer_queue<T> = {base,len,head,tail} with enqueue/dequeue (mod-wrap, hard/soft watermark in a status flag) + an interrupt-safe variant (mask around the head/tail update); the producer/consumer ring any streaming transport + scanout ring reuse.
