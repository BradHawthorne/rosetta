# prim.loader.subbyte_bitstream_phase_unroll -- CANONICAL SPEC (phase-unrolled sub-byte bit-field reader)

TAGS: {level: kernel, form: spec-only}  DOMAIN: loader/
OWNED -- NO APPLE CODE COPIED. Technique re-stated from the understood ExpandingMan macro.
PROVENANCE: GS/OS 6.0.1 ACE Tool 029 v1.2 -- ace.asm ExpandingMan/DoItToIt. Jim Merritt (JAM). (C) Apple 1988,1990. occ. 1.

## ALGORITHM (language-neutral)
Reading fixed-width fields that are NOT a power-of-two-byte size (here 3 or 4 bits) from a packed stream normally costs a per-field shift+mask+bit-position-bookkeeping loop. This idiom ELIMINATES that runtime cost by UNROLLING the read over the PERIOD of the packing. For an N-bit field, the bit alignment repeats with a period P (= LCM(N,8)/N field-positions; ACE uses 16 phases covering a 6-byte group for 3-bit and an 8-byte group for 4-bit). The macro emits ONE specialized extraction per phase -- each phase knows exactly which source word and which fixed shift/rotate sequence yields its field, so there is NO runtime shift-count variable and NO mask-position arithmetic. Phase 0 of each group bulk-loads the source words (lda [srcptr],y for the whole group) into a small buffer; phases 1..P-1 extract from that buffer with hard-coded rol/ror/xba sequences; the last phase bumps the source pointer by the group's byte span. A driver macro (DoItToIt) WHILE-loops phase 0..P-1 to instantiate all of them, and a block driver calls the group 32x to cover a 512-sample block.

## DATA MODEL
- field width N (3 or 4 bits), phase 0..P-1, P=16.
- a per-group source buffer (buff, 8 bytes) holding the words the group spans.
- the extracted field is left-justified-then-masked (`and #%...1110` / `and #%...11110`) so it composes as a table index.
- source advance: +6 bytes (3-bit group) or +8 bytes (4-bit group) at the final phase.

## INVARIANTS
- the phase count P and the group byte-span MUST match the field width: P*N must be a whole number of source bytes (16*3=48 bits=6 bytes; 16*4=64 bits=8 bytes) -- otherwise a phase straddles outside the buffered group.
- phase 0 is the ONLY loader; all other phases read the pre-loaded buffer (so the buffer must hold the whole group before any extraction).
- the source pointer advances ONCE per group (last phase), not per field.
- each phase's shift/rotate sequence is a CONSTANT chosen so the field lands in the same masked position regardless of phase -- this is what makes the consumer (the table index) phase-agnostic.
- the unroll trades CODE SIZE for SPEED (the v1.2 rework: ~5x larger, ~3x faster) -- the canonical size/speed tradeoff of a generated reader.

## EVIDENCE
- ExpandingMan's `&phase SETA (&bytenow AND %1111)` + the 16-arm IF ladder is the literal per-phase specialization; DoItToIt's `WHILE &bytenumber<=15` instantiates exactly P=16.
- the v1.2 notes: 'the innermost loop has been unwound as well'.

## PROVENANCE
GS/OS 6.0.1 ACE Tool 029 -- Jim Merritt (JAM) + Dave Lyons (DAL); (C) Apple 1988,1990. MODE-S owned-redrawn. occ. 1.
