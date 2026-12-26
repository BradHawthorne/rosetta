# prim.io.stream_packet_framer -- CANONICAL SPEC (a wire-protocol byte stream -> length-prefixed timestamped packet records, driven by a per-status operand-count LUT, with running-status + variable-length escape)

**CANONICAL PRIMITIVE:** prim.io.stream_packet_framer
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 MIDI Tool Set input framer (midi.buffer.aii BufInput + bufraw). Owned-redrawn. The engine that turns a flat, asynchronously-arriving wire byte stream into time-stamped, length-delimited message records. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A driver delivers received bytes one at a time (with an optional per-byte device-error flag). The framer (PACKET mode):
1. CLASSIFY: a byte with bit-7 set is a STATUS byte (a new message header); bit-7 clear is a DATA byte.
2. EXPECTED LENGTH: on a status byte, look up MidiLengths[status] = the number of DATA bytes this message carries (a fixed small N for channel messages; $7F00 = variable for system-exclusive; a negative sentinel = a REAL-TIME byte that is passed straight to the app, not buffered).
3. RUNNING STATUS: a data byte arriving with no fresh status reuses the LAST status byte and its length (the wire-protocol optimization where a repeated status header is omitted). When a packet exceeds its expected length, the framer INSERTS the implied status byte and starts a new packet (running-status continuation).
4. VARIABLE-LENGTH ESCAPE: system-exclusive (status $F0) has length $7F00; the framer buffers data until EndSysExcl ($F7), which it inserts automatically and patches the real packet length back into the length field. An IgnoreSysEx mode discards them.
5. EMIT: a completed message is written into the ring as a RECORD = {length word (high bit = error flag), 4-byte time stamp (from the DOC timer), status byte, data bytes}. Malformed packets (wrong length, device error, buffer overflow) get the error bit set + an error code appended; a null packet is synthesized to carry a standalone error.
6. RAW mode: an alternative path that does no protocol interpretation beyond real-time extraction + idle-gap packetization (a new packet starts after >1.5 character-times of silence).

## DATA MODEL

- MidiLengths[$80..$FF] (words): expected data-byte count per status byte; $7F00 = variable; negative = real-time (pass-through).
- PacketStatus/PacketLength/PacketRemain/PacketIndex: the in-flight message state.
- LastStatus / the running-status reuse.
- the ring record: length(word, bit15=error) + timestamp(long) + status + data.

## INVARIANTS

- the status/data classification is by bit-7 ALONE (the MIDI wire invariant); the framer never mis-reads a data byte as a header.
- MidiLengths is indexed by (status*2 - $100) -- a base-relative LUT; the index is bounds-safe because only bit-7-set bytes reach it.
- running-status is correct ONLY if PacketLength is retained across messages (a data byte with no status reuses LastStatus+length) -- the state must persist between bytes AND between driver calls (the framer state lives in the toolset, not the call).
- real-time bytes ($F8..$FF, negative LUT entry) are delivered to the app IMMEDIATELY (not buffered) and do not disturb the in-flight packet -- they can interleave inside another message on the wire.
- a system-exclusive packet's length is back-PATCHED into its length word when EndSysExcl arrives (the length is unknown until then).
- the error bit (length bit-15) makes a malformed packet self-describing in the ring without a side channel.
- the framer is RESTARTABLE at byte granularity across driver calls (it is driven one byte per BufInput call from interrupt context).

## EVIDENCE

BufInput: the `bit #$0080` status/data split; the `asl a / lda MidiLengths-$100,x` LUT; `bmi realtime` for the negative sentinel; the running-status `dec PacketRemain / bpl storedata` overflow-then-insert-implied-status; the systemexcl path that auto-inserts EndSysExcl and patches the length; storeerror that builds a null error packet; the `ora #$8000` error-flag on the length. The MidiLengths table itself is the per-status operand-count contract ($80-$EF channel messages 2 or 1 bytes, $F0=$7F00 sysex, $F8-$FF=$FFFF real-time). bufraw does the >1.5-char idle-gap packetization.

## PROVENANCE

GS/OS 6.0.1 MIDI Tool Set midi.buffer.aii -- Don Marsh (DM 1987). occ.1. MODE-S; no Apple code copied. The MIDI wire protocol (status/data bit-7, running status, sysex) is an open MMA standard, not Apple expression. Cross-ref prim.io.console_state_machine (the byte-stream-interpreter sibling).

## IMPL (LAYER 2) -- ON DEMAND

c: a stream_framer<LenTable, Emit> that classifies each byte, looks up its operand count, applies running-status, handles a variable-length escape, and emits length-prefixed timestamped records -- parameterized by the per-opcode length table + a record emitter. Generalizes beyond MIDI to any wire protocol with a per-opcode operand-count table.
