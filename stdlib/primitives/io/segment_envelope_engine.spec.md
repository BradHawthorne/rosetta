# prim.io.segment_envelope_engine - CANONICAL SPEC (structural / piecewise-linear multi-segment envelope stepped per tick)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Generate a piecewise-linear control curve (here an ADSR amplitude envelope) by stepping a current LEVEL toward a target BREAKPOINT by a per-segment INCREMENT once per fixed tick, and advancing to the NEXT segment when the breakpoint is reached -- the segment list being a per-instrument array of {breakpoint, increment} pairs held in the voice's control block.

PER TICK (one step):
1. If the increment is zero -> SUSTAIN: do not move (the segment holds; e.g. the sustain plateau).
2. Else add the (signed) increment to the current level. Detect arrival at the breakpoint with a DIRECTION-AWARE compare: going UP, arrived when level >= breakpoint OR the add overflowed; going DOWN, arrived when level < breakpoint OR went negative.
3. NOT arrived -> store the new level, emit it (here: log-add with volume -> exp -> DAC), and report 'still running'.
4. ARRIVED -> LOCK the level exactly to the breakpoint (no overshoot), then ADVANCE: read the next segment pointer from the control block, fetch its breakpoint, and CORRECT THE INCREMENT'S SIGN so it points from the current level toward the new breakpoint (negate if the stored increment has the wrong sign for the required direction). Bump the current-segment pointer. Then continue emitting from the new segment in the same tick.
5. When the level reaches the terminal (zero) the engine reports DONE (the caller frees the voice).

RELEASE is just a SEGMENT JUMP: a note-off sets current-segment := the instrument's release-segment index and forces the level to ramp toward the next breakpoint -- the same engine, re-pointed.

## DATA MODEL
- per-voice envelope state (in the GCB): current level (word), increment (signed word), limit/breakpoint (word).
- the segment list (in the VCB, copied from the instrument): an array of 3-byte {breakpoint:byte<<8, increment:word} entries, indexed by a current-segment byte; a release-segment index.
- the tick rate (from the timer oscillator; see periodic tick source).

## INVARIANTS
- ZERO INCREMENT = SUSTAIN: a segment with increment 0 holds forever until an external event (note-off) re-points the segment; the sustain level is just a segment that does not advance.
- DIRECTION-AWARE ARRIVAL + OVERFLOW GUARD: arrival is tested per direction AND with an overflow/underflow check (bvs/bmi), so a large increment that jumps past the breakpoint still triggers the advance (never runs away).
- LOCK TO BREAKPOINT, NO OVERSHOOT: on arrival the level is set EXACTLY to the breakpoint before advancing, so segments join cleanly (no accumulated overshoot/clicks).
- SIGN-CORRECT THE INCREMENT ON ADVANCE: the next segment's increment is forced to the sign that moves the level toward its breakpoint (negate if needed), so the instrument data need not pre-sign its increments for every approach direction.
- ADVANCE CONTINUES IN-TICK: after advancing, processing falls back into the ramp so one tick can cross a zero-length/short segment -- the curve does not stall a tick per breakpoint.
- RELEASE IS A RE-POINT, NOT A SPECIAL CASE: note-off sets current-segment := release-segment; the same per-tick stepper carries the voice to silence. (NoteOff sets current_seg = release_seg*3 and env_lim/inc to ramp.)
- TERMINAL ZERO = VOICE DONE: when the level hits zero the engine returns the 'done' signal the scheduler uses to dealloc the voice.
- THE SEGMENT-ADVANCE IS IRQ-PROTECTED: advancing reads the VCB segment list which a note-off (from an IRQ) could also touch; the advance is php/sei-bracketed.

## EVIDENCE
compute_envelope (Update.aii) `lda gcb_env_inc / beq sustain / bmi going_down`; up path `adc gcb_env_cur / bvs hit_it / cmp gcb_env_lim / bcs hit_it`; down path mirror; `contin: sta gcb_env_cur` then the log_exp emit. hit_it `lda gcb_env_lim / sta gcb_env_cur` (lock), `ldy #vcb_current_seg / lda (gcb_vcb),y / tay / lda (gcb_vcb),y` (next breakpoint), the going_up/going_down sign-correct (`eor #$FFFF / inc a`), `inc a / inc a / sta (gcb_vcb),y` (bump seg ptr), `brl contin`. NoteOff sets `vcb_release_seg*3 -> vcb_current_seg`, `gcb_env_cur -> gcb_env_lim`, `#1 -> gcb_env_inc`. NoteOn seeds the first segment. `sustain: ldx gcb_env_cur` returns the done/not flag.

## PROVENANCE
GS/OS 6.0.1 Note Synthesizer Tool #25 Update.aii (compute_envelope) + NoteOn (seed) + NoteOff (release jump) - Gus Andrade, J. William Mauchly (1986-87); (c) Apple 1986-1991. occ. 1. Behavior understanding; no Apple code copied. Composes prim.math.log_exp_amplitude; a general piecewise-linear interpolator.
