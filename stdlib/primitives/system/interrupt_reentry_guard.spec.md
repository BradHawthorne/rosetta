# prim.system.interrupt_reentry_guard -- CANONICAL SPEC (a one-shot ACTIVE flag detecting self-re-entry via the routine's own interrupt, degrading to a safe poll-only path)

**CANONICAL PRIMITIVE:** prim.system.interrupt_reentry_guard
**TAGS:** {level: structural, form: spec-only}  DOMAIN: system/

> MODE-S distillation of the GS/OS 6.0.1 MIDI Tool Set read/write entry guards (midi.read.aii MRactive, midi.write.aii MWactive). Owned-redrawn. The pattern by which a routine that triggers its own re-entry (by polling I/O that may fire an interrupt) detects the re-entry and degrades safely. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

MidiReadPacket/MidiWritePacket poll MIDI input as a side effect (to avoid data loss while busy). That poll may fire the MIDI input interrupt, which may call back into the SAME routine (re-entrancy through the routine's own action). To stay correct:
1. On entry, test a single ACTIVE flag (MRactive/MWactive).
2. If ALREADY active -> this is a RE-ENTRY. Do the MINIMAL safe action only: `jsl MidiInputPoll` (service the input that triggered us) and RETURN with a zero result. Touch nothing else (do not re-walk the buffer, do not transfer a packet -- the outer invocation owns that state mid-update).
3. If NOT active -> mark active (set the flag), do the full work, clear the flag on exit (every exit path, including error paths, clears it).

## DATA MODEL

- the ACTIVE flag (word): 0 = idle, non-zero = an invocation is in progress.

## INVARIANTS

- the flag is set BEFORE any action that could re-enter, and cleared on EVERY exit (normal, error, array-too-small) -- a leaked flag would permanently degrade the routine to poll-only.
- a re-entry does the safe SUBSET (poll only), NOT a block/spin and NOT the full operation -- the outer invocation's partial buffer/index state is never touched by the inner one.
- the guard is for SELF-re-entry through the routine's own poll side effect; it is distinct from a mutual-exclusion lock (which would deadlock here, since the outer holder cannot proceed until the inner returns).
- the re-entry detection is at the START, before the interrupt-enable check, so an interrupt arriving the instant before the flag is read still re-enters cleanly.

## EVIDENCE

MidiReadPacket: `lda MRactive / bne reentry`, reentry = `jsl MidiInputPoll / ldx #0 / jmp reenterdone`; `dec a / sta MRactive` to mark active; `stz MRactive` on done1/arrayerror (every exit). MidiWritePacket mirrors it with MWactive. The comment 'this is reentry via interrupt' / 'don't do anything on reentrant call' is the explicit intent.

## PROVENANCE

GS/OS 6.0.1 MIDI Tool Set midi.read.aii + midi.write.aii -- Don Marsh (DM 1987-88). occ.1. MODE-S; no Apple code copied. Cross-ref prim.system.reentrant_host_state (the singleton-guard sibling, occ-bump).

## IMPL (LAYER 2) -- ON DEMAND

c: a self_reentry_guard(flag, safe_subset_fn) wrapper: on re-entry run only the safe subset; else run the full body with the flag set, cleared on every exit. The degrade-not-block contract distinguishes it from a mutex.
