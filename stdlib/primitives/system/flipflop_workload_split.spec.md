# prim.system.flipflop_workload_split - CANONICAL SPEC (kernel / amortize an expensive per-tick task across alternate ticks)

TAGS: {level: kernel, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
When a periodic service must do a CHEAP update every tick and an EXPENSIVE update less often, split the expensive task across ALTERNATE ticks using a per-item TOGGLE bit (stored in a spare bit of a field the item already has), so the expensive work runs at HALF the tick rate and the per-tick cost is bounded -- without a separate counter per item.

PER ITEM, PER TICK:
1. Always do the cheap part (here: the envelope step).
2. Read the item's toggle bit (a spare high bit of its identity/flags byte).
3. If the toggle is CLEAR (the 'flip'): do the EXPENSIVE part (here: recompute pitch / vibrato -> DOC freq) and SET the toggle.
4. If the toggle is SET (the 'flop'): SKIP the expensive part and CLEAR the toggle.

Thus each item's expensive task runs every other tick, and across many items the expensive work is naturally STAGGERED (items toggle independently), spreading the load.

## DATA MODEL
- a per-item toggle bit, stored in a spare bit of an existing per-item byte (here bit 7 of the generator ID byte -- the low nibble is the real ID, bit 7 is the flip-flop, the pitch-bend range packs the middle bits).
- the cheap task and the expensive task.

## INVARIANTS
- TOGGLE LIVES IN A SPARE BIT, NOT A NEW FIELD: the flip-flop reuses an unused high bit of an existing field (the ID byte) -- no extra per-item storage. The real field value is recovered by masking the spare bit off when used.
- CHEAP EVERY TICK, EXPENSIVE EVERY OTHER: the cheap part is unconditional; only the expensive part is gated by the toggle. Correctness must tolerate the expensive part at half rate (here pitch updates at ~100 Hz while the envelope steps at ~200 Hz -- inaudible).
- TOGGLE FLIPS REGARDLESS OF PATH: both the do-it and skip-it branches flip the bit, so the alternation is exact (never two expensive ticks or two skips in a row for one item).
- STAGGER IS EMERGENT: items are not phase-locked; their toggles start wherever and run independently, so the expensive work spreads across ticks rather than all firing on the same tick.
- MASK THE SPARE BIT WHEN USING THE FIELD: every read of the host field for its REAL purpose masks the toggle bit off (and the pitch-bend bits) so the flip-flop does not corrupt the field's value.

## EVIDENCE
Update.aii inner loop: after compute_envelope, `lda gcb_ID / bmi bitset` (test the flip-flop = bit 7); flip path `ora #$80 / sta gcb_ID / jsr pitch_out` (do pitch + set); flop path `and #$7F / sta gcb_ID` (skip + clear). The comment 'hi bit is flip flop... we do freq every other update' is the source-grounded technique. The low nibble of gcb_ID is the real ID (masked `and #$0F` when checking ownership); the pitch-bend range packs bits 4-6 -- so bit 7 is the only spare, exactly where the flip-flop lives.

## PROVENANCE
GS/OS 6.0.1 Note Synthesizer Tool #25 Update.aii (the update flip-flop) - Gus Andrade, J. William Mauchly (1986-87); (c) Apple 1986-1991. occ. 1. Behavior understanding; no Apple code copied. A load-amortization idiom; cross-ref prim.system.periodic_tick_service.
