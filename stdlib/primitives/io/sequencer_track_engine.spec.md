# prim.io.sequencer_track_engine - CANONICAL SPEC (manager / timestamped multi-track event recorder + player with tempo mapping)

TAGS: {level: manager, form: spec-only}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Record and play back a time-ordered stream of control events (a MIDI sequence) organized into independent TRACKS, with a tempo-mapped clock so events are stamped/replayed in MUSICAL time (ticks/beat/measure) not wall time. The engine runs a clock advanced by the periodic tick, compares each stored item's timestamp against the clock, dispatches due items to the realtime queue and/or MIDI out; recording stamps incoming items with the clock into a record buffer.

SEQUENCE ITEM (fixed 8 bytes): {track, timestamp hi+lo, byte-count, status/chan, data1, data2, end-marker}. A buffer = contiguous items + an end sentinel.

PLAYBACK (PlaySeq each tick):
1. walk items from the play cursor while item.timestamp <= clock.
2. TRACK FILTER: skip non-play tracks; per-track OUTPUT-STATE = queue-only/MIDI-only/both; per-track CHANNEL-REMAP can force the channel.
3. NON-MIDI items (markers, beat-set, relative-tempo) handled inline (callback, beat change, tempo delta with min/max clamp).
4. dispatch MIDI items to the realtime command ring and/or MIDI-out buffer; advance the cursor by stride.

RECORDING (wire/realtime path): stamp the message with the clock, append an 8-byte item for the armed record track, guard buffer-full.

TEMPO MAPPING:
- CalcTime: (measure, beat, ticks/beat, beats/measure) -> absolute ticks.
- CalcMeasure: inverse -- ticks -> (measure, beat, fraction) by div/mod against ticks/beat + beats/measure.
- SetTempo maps a 0..255 BPM index through TempoTbl to a per-tick STEP; SetRelTempo adds a delta with clamp.

EDIT OPS: Locate (time-keyed scan), Merge (combine two ordered buffers via a memory search/move helper), DeleteTrack (filter a track), LocateEnd (find the sentinel).

## DATA MODEL
- sequence buffers: contiguous 8-byte items, end-sentinel; separate record+play buffers + cursors.
- per-track arrays: play-enable (PlayTrack), output-state (SeqOutState), channel-remap (TChanList).
- musical clock: Timer (int+frac), Meter (beat comparator), Tempo (per-tick step), BeatTicks, TempoBPM, Seq_Status (count-off/key-start), SeqFlags (play/record/metro).

## INVARIANTS
- items are TIME-ORDERED within a buffer; playback is a single forward walk gated by timestamp<=clock (no re-sort at play time).
- the clock advances ONLY from the periodic tick and freezes during key-wait/count-off so recording syncs to first key.
- record-buffer-full + queue-full are explicit errors; a partial item is never committed.
- tempo changes clamp BPM to [min,max]; per-tick step from a table (no per-tick divide).
- track filtering + channel-remap applied at dispatch, leaving stored items unmodified (the buffer is the truth).

## EVIDENCE
PlaySeq walks [PlayBufStart] items, cmp Timer+2/bgt noSeqPacket time-gate, SeqOutVec (Both/MIDI/Q), TChanList channel-force, NonMIDIVec (marker/beat/tempo). ItemSize=8. CalcTime/CalcMeasure = tool calls #$20/#$21. SetTempo indexes TempoTbl; SetRelTempo clamps 0..$FF. Merge IMPORTs SearchMem. Seq_Status SS_CountOff/SS_KStart gate the clock in UpdateTimer.

## PROVENANCE
MIDI Synth Tool Set (#$23 / Tool035), GS/OS 6.0.1 -- engine + tool calls by the MIDISynth team; dated fixes by Dave Lyons (DAL) 24-Oct-91 / 20-Oct-91 / 10-Oct-91 / 5-Feb-92. Apple Computer 1990-92. Files: MIDISynth.aii, NoteOn.aii, NoteOff.aii, Update.aii, Buffer.aii, Midi.Driver.aii, Midi.Control.aii, Tables.aii, ToolCalls.aii, ns.equ, Note.Macros. (occ. 1; consumes spsc_command_ring + periodic_tick_irq_timer)
