# prim.system.panic_exhaustive_emit -- CANONICAL SPEC (the targeted-vs-exhaustive recovery pair: emit the reset command for tracked resources, or brute-force for ALL possible ones)

**CANONICAL PRIMITIVE:** prim.system.panic_exhaustive_emit
**TAGS:** {level: structural, form: spec-only}  DOMAIN: system/

> MODE-S distillation of the GS/OS 6.0.1 MIDI Tool Set note recovery (midi.notes.aii TurnOffNotes/PanicNotesOff + the note bit-array). Owned-redrawn. The pattern for returning an external device to a known-quiescent state. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

When output is flushed, every note currently sounding on the external synth must be turned off (else stuck notes). Two strategies:
1. TRACKED (TurnOffNotes): a bit-array (256 notes x 16 channels, on the note direct page) records which notes are on -- set on a note-on packet, cleared on note-off (NoteOnOff, via paired noteon/noteoffmask LUTs). To recover, SCAN the array for set bits and emit a note-off ONLY for each tracked-on note (+ one 'all notes off' controller per channel that had any). Minimal traffic; correct iff the tracker is accurate.
2. PANIC (PanicNotesOff): brute force -- for each channel (or all 16), emit an 'all notes off' controller AND an individual note-off for EVERY pitch 0..127. Ignores the tracker entirely. Used when the tracker may be stale (mode switch, raw mode, external desync) -- guarantees quiescence at the cost of 128+ messages/channel.
Each emitted packet is retried until the output ring accepts it (`_MidiWritePacket` returns 0 result if the buffer is full -> loop and retry).
The tracker maintenance: NoteOnOff sets/clears the bit by (channel,pitch) index using the on/off mask LUTs; a note-on with zero velocity is treated as a note-off (the MIDI convention); ClearNotes/ClearNotesChannel zero the array (4 notes per loop via an AND-mask for a channel).

## DATA MODEL

- the note bit-array: 256 entries (one per channel*16+something) of per-channel bits on DP3; noteonmask[16] / noteoffmask[16] = the set/clear bit for each channel.
- the packet template on the stack (length+timestamp+status+pitch) reused per emit.

## INVARIANTS

- the tracked form emits the MINIMUM (only known-on notes) and is correct only while the tracker is maintained; switching to raw mode CLEARS the tracker (ClearNotes) because tracking stops mid-buffer (a documented correctness boundary).
- the panic form is STATE-INDEPENDENT: it brings the device quiescent regardless of tracker accuracy -- the recovery-of-last-resort.
- every emit RETRIES until buffered (the output ring may be full; the recovery must not drop an off command) -- a note-off is never lost.
- a zero-velocity note-on is a note-off (the bit is cleared, not set) -- the MIDI running-status convention.
- the channel clear ANDs 4 array words per loop with the channel's off-mask (a vectorized clear).

## EVIDENCE

TurnOffNotes scans the array (`bit 0,x / bne foundnoteon`) and emits off only for set bits + an all-notes-off per channel; PanicNotesOff loops channels then pitches 127..0 emitting unconditionally. Both retry (`pla / beq sendXoff`). NoteOnOff sets noteonmask / clears noteoffmask by index, with the zero-velocity-is-off check (`bit #$FF00 / beq noteoff`). ClearNotesChannel ANDs 4 words/loop. setoutmode clears the pad when switching to raw mode (the tracking-boundary invariant).

## PROVENANCE

GS/OS 6.0.1 MIDI Tool Set midi.notes.aii -- Don Marsh (DM 1987). occ.1. MODE-S; no Apple code copied. Cross-ref prim.io.canned_command_issuer + prim.system.alloc_bitmap_firstfit (occ-bumps). Sibling of the SCSI auto_request_sense / bus-reset recovery (pass2).

## IMPL (LAYER 2) -- ON DEMAND

c: a recover_quiescent(mode) with a tracked path (scan an occupancy bitmap, emit reset per set bit) and a panic path (emit reset for the full resource space), each retry-until-accepted. Generalizes to any device-quiescence recovery (MIDI all-notes-off, SCSI reset, channel reset).
