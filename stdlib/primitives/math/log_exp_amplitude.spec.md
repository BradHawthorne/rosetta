# prim.math.log_exp_amplitude - CANONICAL SPEC (kernel / multiply-free scaling via add-of-logs + exp LUT)

TAGS: {level: kernel, form: asm}  DOMAIN: math/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Multiply two quantities that are (or can be kept) in a LOGARITHMIC representation by ADDING their log values and taking one EXPONENTIAL table lookup -- replacing a full multiply with an add + a LUT load. Here: the instantaneous amplitude sent to the DAC = envelope-level x note-volume, both held as 7-bit log values [0..127], so:

1. Hold the envelope level in the HIGH byte of a running accumulator (so it is naturally a [0..127] log value after `xba`).
2. ADD the note's volume log [0..127] to the envelope log.
3. SUBTRACT a bias (here 127) to recentre the sum (two logs each up to 127 sum up to 254; the bias maps the usable range back into the table's [0..127] index domain and makes anything below the audible floor go negative).
4. CLAMP: if the biased sum is negative (below the audibility floor), substitute 0 (silence index) -- 'below zero is inaudible'.
5. EXP-LOOKUP: index the 128-entry exponential/antilog table with the clamped sum; the table value is the LINEAR amplitude to write to the device volume register.

The same add-of-logs serves the LFO/vibrato DEPTH path (a log vibrato shape + a log depth, summed, exp-looked-up to a linear pitch deviation).

## DATA MODEL
- two log operands, each [0..127] (7-bit log, e.g. envelope level + volume).
- the BIAS constant (127) that recentres the sum into the index range.
- the EXP/antilog LUT: 128 entries mapping log-index -> linear value (here output_table: monotone, ~1 at the low end rising to 255 at index 127 -- a roughly-exponential curve).
- output: the linear scaled value (here the DAC volume code).

## INVARIANTS
- LOGS ADD, LINEARS MULTIPLY: the whole point -- A_log + B_log, ONE exp lookup == A_lin * B_lin, with NO multiply opcode. Valid only while both operands are kept log-scaled end to end.
- BIAS RECENTRES, CLAMP FLOORS: subtract the bias then clamp-negatives-to-silence; without the clamp a quiet sum wraps to a LOUD index (the floor is a correctness invariant, not an optimization).
- THE TABLE IS THE EXP, AUTHORED ONCE: the antilog curve lives in the LUT (output_table); accuracy/voicing is a property of the table, not the code -- retune by editing the table.
- INDEX IS BYTE-WIDE, RANGE-SAFE: after bias+clamp the index is guaranteed [0..127] (or 0); the lookup never reads out of the 128-entry table.
- 8-BIT FOR THE LOG MATH, THEN WIDEN: the add/bias/clamp run in 8-bit memory (the logs are bytes); the result widens as needed for the device write.

## EVIDENCE
compute_envelope (Update.aii) keeps the envelope in the acc high byte, `xba` to get env [0..127], `clc / adc gcb_volume` (add the volume log), `sec / sbc #127` (bias), `bpl audible` else `lda #0` (clamp to silence), `tax / lda >output_table,x` (exp lookup), then writes that to the DOC volume register (twice, for the oscillator pair). pitch_out does the same shape for vibrato: `lda >vibrato_table,x / adc gcb_vib_depth / sbc #127 / bmi no_nothin / tax / lda >output_table,x` (the LFO depth via add-of-logs). The output_table is the 128-entry antilog (1,1,...,2,3,4,...,255). The 'add two logs together' comment in freq.aii is the source-grounded technique name.

## PROVENANCE
GS/OS 6.0.1 Note Synthesizer Tool #25 Update.aii (compute_envelope) + freq.aii (pitch_out vibrato) + Tables.aii (output_table) - Gus Andrade, J. William Mauchly (1986-87); (c) Apple 1986-1991. occ. 2 (envelope + vibrato). Behavior understanding; no Apple code copied. The log-domain alternative to prim.math.mul_shiftadd.
