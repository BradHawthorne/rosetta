# prim.math.equal_temperament_pitch - CANONICAL SPEC (kernel / log-pitch -> linear-frequency via octave-fold + 1-octave LUT)

TAGS: {level: kernel, form: asm}  DOMAIN: math/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Convert a LOGARITHMIC pitch value (linear-in-pitch: a fixed step = a fixed musical interval, here 256 units = one semitone, 12*256 = one octave) into a LINEAR frequency word for a phase-accumulator oscillator -- WITHOUT a full-range table or any exponential per call -- by exploiting that frequency doubles every octave (a power of two):

1. FOLD DOWN TO THE TOP OCTAVE: repeatedly subtract one-octave (12*256) from the pitch, counting the subtractions, until the remainder is within the top octave (the subtract underflows / goes negative, then back up once). The count = how many octaves BELOW the top the note sits.
2. LOOK UP the in-octave remainder (now a value spanning exactly one octave) in a TOP-OCTAVE frequency table (the only table needed -- one octave of equal-tempered frequencies at full resolution; index by the remainder, here word-aligned so mask the low bit).
3. SHIFT DOWN: divide the looked-up top-octave frequency by two (logical shift right) once for EACH octave the note was below the top. Because an octave is exactly a factor of two, the shift is exact -- no second table, no multiply.

The result is the oscillator frequency word. A cap on the octave count (here max 10) bounds the loop and clamps sub-audible pitches.

## DATA MODEL
- input: a 16-bit logarithmic pitch (units: 1/256 semitone; one octave = 12*256 = 3072).
- the TOP-OCTAVE LUT: one octave of frequency words at the target resolution (here ~one entry per 1/256 semitone... actually per pitch-step, ~1500 words for the DOC), tuned to the device clock (892337.5 Hz DOC clock, middle-C = 261.625565 Hz).
- output: a 16-bit oscillator frequency word.
- the octave-size constant (12*256) and the max-octave cap.

## INVARIANTS
- ONE TABLE, NOT TWELVE OCTAVES: only the TOP octave is tabulated; lower octaves are derived by shifting. Storing all octaves would be ~10x the table for no accuracy gain (octaves ARE exact factors of two).
- FOLD BY SUBTRACT, NOT DIVIDE: the octave count comes from a subtract-and-count loop (the value is small, the loop is short), not a divide; the remainder falls out for free.
- SHIFT IS EXACT PER OCTAVE: one LSR per octave below the top is an exact /2 (the equal-temperament octave = exactly x2 in frequency); error does not accumulate.
- INDEX MASKED TO TABLE STRIDE: a word table is indexed by (remainder & ~1) so an odd pitch step lands on a word boundary.
- OCTAVE COUNT CAPPED: the loop has a max octave count (10); a pitch below the lowest representable clamps to the bottom rather than shifting to zero/garbage.
- NATIVE 16-BIT: runs in full 16-bit M+X (longa/longi on); the device frequency word is 16-bit.

## EVIDENCE
PitchToFreq (freq.aii) `ldy #10` (max octave), `sec / sbc #octave / bmi hitbottom`, then `loop: dey / sbc #octave / bpl loop` (fold), `hitbottom: adc #octave` (back up), `and #$FFFE / tax / lda >freqtable,x` (masked word lookup), then `dey / bmi done / shift: lsr A / dey / bpl shift` (one /2 per octave). The freqtable header documents the 892337.5 DOC clock + middle-C reference; the table is one octave of words. `octave equ 12*256` is the semitone-resolution octave step.

## PROVENANCE
GS/OS 6.0.1 Note Synthesizer Tool #25 freq.aii (PitchToFreq) + Tables.aii (freqtable) - Gus Andrade, J. William Mauchly (1986-87); (c) Apple 1986-1991. occ. 1. Behavior understanding; no Apple code copied. Uses prim.system.bounded_table_lookup for the in-octave load.
