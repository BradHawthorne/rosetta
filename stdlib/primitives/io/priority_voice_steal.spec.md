# prim.io.priority_voice_steal - CANONICAL SPEC (structural / priority-ranked pool allocator with stealing + aging)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Allocate one of a FIXED pool of N scarce hardware resources (here: 14 synthesizer 'generators') to a request that carries a PRIORITY, using a single byte-per-resource priority table as the whole allocator state. The policy in ONE linear scan:

1. A resource with priority 0 is FREE -- take the first one immediately (the fast path).
2. While scanning, AGE every busy resource: decrement its priority by one (down to but never past 1), so older/quieter notes become more stealable over time without a separate timer -- the aging is folded into the allocation scan itself.
3. A resource with priority >= a SACRED threshold (here 128) is UNTOUCHABLE -- skip it entirely (it is mid-service or otherwise locked; see the priority-token mutex below). Never its candidate.
4. Track the MINIMUM priority seen (and its index) across the scan.
5. If no free resource was found: compare the tracked minimum against the REQUEST's priority. If the weakest existing resource is STRICTLY weaker than the request, STEAL it (return its index); otherwise FAIL with a 'none available' error -- a request never displaces an equal-or-stronger holder.
6. On allocation, write the request's priority into the taken slot.

DEALLOCATE: zero the slot's priority (-> free) and clear its identity/owner byte, then quiesce the underlying hardware unit.
RELEASE-SOFTEN (a voluntary downgrade, e.g. note-off): HALVE the slot's priority (priority >>= 1) so a released-but-still-ringing voice becomes preferentially stealable while it finishes, without freeing it outright.

## DATA MODEL
- the priority table: one byte per resource, 0 = free, 1..127 = busy (lower = more stealable), >=128 = sacred/locked.
- the request priority (the caller's importance).
- a running {min-priority, min-index} pair during the scan.
- the per-resource OWNER/identity byte (cleared on dealloc) -- distinct from the priority byte.

## INVARIANTS
- ZERO MEANS FREE, AND IS THE FAST PATH: the first 0-priority slot short-circuits the scan; aging/min-tracking only matters when nothing is free.
- AGING IS FLOORED AT 1, NEVER 0: decrement-toward-1 (the `dec / bne / inc` clamp) so aging alone never spuriously frees a still-playing voice -- only an explicit dealloc reaches 0.
- SACRED BAND IS INVIOLABLE: priority >= 128 is skipped as a candidate AND its priority is NOT aged; this band is reserved for a slot that is mid-service (the mutex token, below) so the allocator cannot race the service routine.
- STEAL ONLY THE STRICTLY-WEAKER: a request steals iff min < request; equal priority does NOT steal (first-come holds its ground). The compare is `min >= request -> fail`.
- ALLOC IS NON-REENTRANT, RUNS IRQ-MASKED: the scan reads-modifies-writes the shared table and must be atomic against the service IRQ; it runs with interrupts disabled (php/sei ... the exit restores). A service routine that could be interrupted by alloc instead RAISES its slot into the sacred band first (the cooperating mutex).
- DEALLOC QUIESCES THE HARDWARE: freeing a slot is not just a table write -- the bound hardware unit is also driven to idle (halt), so a freed voice does not keep emitting.
- RELEASE HALVES, DOES NOT FREE: a soft release (note-off) shifts priority right by one; the voice keeps playing (its envelope finishes) but is now near the top of the steal list.
- THE INDEX IS THE LOGICAL UNIT, MASKED LEGAL: the returned index is masked to the legal range ($00..$0D here) before return -- a guard against a stale/over-range scan result (the 8/19/87 md fix: 'legal values in $00..$0D').

## EVIDENCE
AllocGen (alloc.aii) inits `min=255`, loops y=0..13: `lda [priority_table],y / beq found_zero` (free fast path); `bmi sacred` (>=128 skip); `dec a / bne / inc a` (age, floored at 1); `cmp min / bge too_high` else save new min + `tyx`. After the scan: `lda min / bmi none_avail / cmp Priority,s / bge none_avail / txy` (steal iff strictly weaker). found_zero masks `and #$000F` then writes the request priority back. DeAllocGen `stz gcb_ID` + writes 0 to the priority slot + halts both oscillators. NoteOff does `lda (priority),y / lsr a / sta` (halve on release). Update + NoteOn write 255 into the slot while servicing (the sacred lock). The MIDI poll is interleaved at y=4 and y=9 so the scan does not starve MIDI. The dated md fix 'AllocGen returning gen numbers > $15' is the legal-range mask invariant.

## PROVENANCE
GS/OS 6.0.1 Note Synthesizer Tool #25 alloc.aii (AllocGen/DeAllocGen) + NoteOff (release-halve) + Update (sacred-raise) - Gus Andrade, J. William Mauchly (1986-87), Matt Denman (the legal-range mask fix 19-Aug-87); (c) Apple 1986-1991. occ. 1. Behavior understanding; no Apple code copied. Allocates over prim.io.logical_channel_map; sibling eviction family of prim.system.lru_cache.
