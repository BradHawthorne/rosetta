# prim.math.lfo_phase_accumulator - CANONICAL SPEC (kernel / free-running phase-accumulator LFO with a shaping table)

TAGS: {level: kernel, form: asm}  DOMAIN: math/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Generate a slow periodic modulation value (here a vibrato pitch deviation) by a PHASE ACCUMULATOR: each tick, add a per-voice INCREMENT to a running PHASE byte (it wraps at 256 = one LFO period, so the increment sets the LFO rate). The phase's sign bit splits the cycle into two half-waves; the magnitude indexes a SHAPING TABLE that turns the linear phase ramp into the desired waveform (here a log/triangle vibrato shape); the looked-up shape is then scaled by a DEPTH and signed by the half-wave, producing the bipolar modulation.

PER TICK:
1. If depth is zero, output zero (no modulation) -- fast skip.
2. phase := phase + increment (8-bit wrap = the period).
3. If phase >= 0 (top half): index the shaping table by phase, combine with the depth (here via the log-add amplitude path), output POSITIVE deviation.
4. If phase < 0 (bottom half): negate the phase magnitude (eor #$FF), index the SAME shaping table, combine with depth, output NEGATIVE deviation (eor #$FFFF on the result).
5. Scale to the modulation range (here ASL for +-512) and hand back the signed deviation to be added to the carrier (the pitch).

## DATA MODEL
- per-voice {phase byte, increment byte (= rate), depth byte}.
- the SHAPING LUT (here vibrato_table, 128 entries: a half-cycle shape, mirrored by the sign-split).
- output: a signed modulation value in the carrier's units (here pitch, 1/256 semitone).

## INVARIANTS
- PHASE WRAPS = PERIOD; INCREMENT = RATE: the 8-bit phase auto-wraps at 256; a bigger increment = a faster LFO. No comparison/reset needed -- the wrap IS the period boundary.
- SIGN-SPLIT MIRRORS ONE HALF-TABLE: only a half-cycle is tabulated; the bottom half reuses it via magnitude-negate (eor #$FF on the index, eor #$FFFF on the result) -- half the table for a full symmetric wave.
- DEPTH-ZERO SHORT-CIRCUITS: depth 0 returns 0 immediately (no table touch) -- a disabled LFO costs almost nothing.
- FREE-RUNNING, NOT RETRIGGERED: the phase accumulates continuously across notes unless explicitly reset (NoteOn zeroes vib_cur to start the LFO at phase 0) -- the modulation is independent of the carrier's events.
- DEPTH APPLIED IN THE LOG DOMAIN: the shape+depth combine via add-of-logs + exp (log_exp_amplitude), so the depth scales the shape multiplicatively without a multiply.
- BIPOLAR OUTPUT, CARRIER-ADDED: the result is signed and ADDED to the carrier (pitch), not multiplied -- the LFO is an offset generator.

## EVIDENCE
pitch_out (freq.aii): `lda gcb_vib_depth / beq no_nothin` (depth-0 skip), `lda gcb_vib_inc / clc / adc gcb_vib_cur / sta gcb_vib_cur` (accumulate), `bmi below` (sign split); top half `tax / lda >vibrato_table,x / adc gcb_vib_depth / sbc #127 / tax / lda >output_table,x` (shape + log-depth + exp); bottom half `eor #$FF / tax / ...` (mirror) then `eor #$FFFF` (negate result); `vib_out: asl a` (range +-512). NoteOn does `stz gcb_vib_cur` (reset phase at note start). The pitch-bend is summed in the same routine (a static offset added to the LFO output before the carrier add).

## PROVENANCE
GS/OS 6.0.1 Note Synthesizer Tool #25 freq.aii (pitch_out LFO) + Tables.aii (vibrato_table) - Gus Andrade, J. William Mauchly (1986-87); (c) Apple 1986-1991. occ. 1. Behavior understanding; no Apple code copied. Pairs with prim.math.log_exp_amplitude; modulates prim.math.equal_temperament_pitch.
