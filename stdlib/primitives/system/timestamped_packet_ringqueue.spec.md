# prim.system.timestamped_packet_ringqueue -- CANONICAL SPEC (an interrupt-safe single-producer/single-consumer byte ring of variable-length self-describing records, with a wrap-reserve guard)

**CANONICAL PRIMITIVE:** prim.system.timestamped_packet_ringqueue
**TAGS:** {level: structural, form: spec-only}  DOMAIN: system/

> MODE-S distillation of the GS/OS 6.0.1 MIDI Tool Set buffering (midi.buffer.aii Empty/Buf In/Out + the equ.aii In/OutBuf field set). Owned-redrawn. The ring that carries variable-length, length-prefixed message records between an interrupt producer and an application consumer. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A fixed byte buffer holds a queue of variable-length records. Four indices: head (consumer read point), tail (producer write point), size (buffer length), end (= size - AveDataSize, the wrap threshold). Each record is self-describing: a length word (bit15 = error flag) is its first field, so the consumer advances head by exactly one record without external framing.
- WRITE (producer, interrupt): before writing a record, check there is room (head - tail, adjusted +size if tail>head, >= AveDataSize); write the length + timestamp + payload; if tail would pass `end`, and there is room before head, WRAP tail to 0 (never split a record -- `end` reserves a max-record tail margin); never let tail LAP head (full -> overflow error packet).
- READ (consumer): if head+1 == PacketIndex (the producer's last-committed index) there is no complete record; else read the length word at head, copy the record out, advance head by the record length (wrapping at size), clearing the error flag bit from the copied length.
- the OCCUPANCY count (used for max-watermark + info queries) = tail - head - 1, + size if head > tail.
- EMPTY resets head=0, tail=1 (the 1-offset keeps head!=tail meaning 'data', head+1==tail meaning empty for the producer's commit discipline).

## DATA MODEL

- head/tail/end/size (words); AveDataSize (the reserve margin = a typical record size).
- PacketIndex: the producer's last-COMMITTED record start (the consumer compares head+1 to it to detect a complete record -- separating 'bytes written' from 'record committed').
- MaxChars: a high-watermark the consumer can read+reset (info function).
- the record: length(word, bit15=err) + timestamp(long) + payload.

## INVARIANTS

- SPSC interrupt-safe: the producer owns tail+PacketIndex, the consumer owns head; the only shared read is each other's index. Critical sections (php/sei) bracket the multi-word index updates so an interrupt producer never sees a half-updated consumer head (EmptyInBuf/EmptyOutBuf are sei-bracketed).
- `end = size - AveDataSize` guarantees a maximum-size record can always be written contiguously near the buffer end without wrapping mid-record -- wrapping happens at record boundaries only.
- a record is NEVER split across the wrap; the producer wraps tail to 0 before writing if the record wouldn't fit.
- the length word's bit-15 carries the error flag IN-BAND -- no parallel error queue.
- the commit discipline (PacketIndex vs tail) lets the producer write a partial record (bytes in, tail advanced) that the consumer does NOT see until PacketIndex is updated (record committed) -- the partial-packet-invisible invariant.
- buffer-full is detected by tail lapping head; on full, an overflow error packet is synthesized (the queue self-reports overflow in-band).

## EVIDENCE

The equ.aii In/OutBuf field set (Handle/Addr/Size/Head/Tail/End/MaxChars + the Packet* commit fields). EmptyInBuf/EmptyOutBuf (head=0/tail=1 reset, sei-bracketed). The control.aii initinbuffer computes InBufEnd = size - AveDataSize. The buffer.aii storedata/packetdone wrap + lap-head logic; the `ora #$8000` in-band error flag; the discardpacket consumer advance-by-length in control.aii; the 3x occupancy calc (tail-head-1 +size) in info.aii inbufchars/outbufchars + read.aii getmax.

## PROVENANCE

GS/OS 6.0.1 MIDI Tool Set midi.buffer.aii + midi.equ.aii -- Don Marsh (DM 1987). occ.1. MODE-S; no Apple code copied. Cross-ref prim.io.event_queue (the fixed-stride queue sibling, occ-bump).

## IMPL (LAYER 2) -- ON DEMAND

c: an spsc_record_ring<Reserve> with put_record(len,bytes)/get_record(), a wrap-reserve = max-record margin, in-band length+error framing, and a separate commit index for partial-write invisibility. The SPSC commit-index discipline is the canonical foreground-producer / interrupt-or-DMA-consumer scanout-ring shape.
