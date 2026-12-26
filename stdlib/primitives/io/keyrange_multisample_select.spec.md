# prim.io.keyrange_multisample_select - CANONICAL SPEC (structural / ordered upper-bound key-zone selection)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Given a request KEY and a small ASCENDING list of {threshold-key, payload} records, select the payload of the FIRST record whose threshold-key is greater than (or >=) the request key -- i.e. find which contiguous KEY ZONE the request falls into, and return that zone's payload. Here: a multisampled instrument stores, per oscillator, a list of wave records ordered by 'top key', and a played note picks the wave whose top-key first covers the note -- so a single instrument uses different sample data across the keyboard (the classic key-split / multisample).

1. Mask the request key to its legal range (here 7-bit, & $7F).
2. Walk the list from the bottom, comparing the request key to each record's threshold-key, striding by the record size.
3. STOP at the first record whose threshold-key exceeds the request key (`request < topkey`) -- that record's payload (wave address/size/ctrl/pitch) is the selection.
4. The list is terminated by construction (the last record's top-key covers the top of the range), so the scan always resolves.

The instrument holds TWO such lists (one per oscillator of the voice pair), located back-to-back; the B-list start is computed from the A-list COUNT x record-size (so the two key-splits can differ, e.g. a detuned/layered pair).

## DATA MODEL
- the request key (here a 7-bit semitone).
- the zone list: an array of records each beginning with a threshold-key byte, ascending; the rest of the record is the payload (here wavepointer: topkey, addr, size, ctrl, pitch = 6 bytes).
- a record stride and (for the second list) a count used to locate the next list.

## INVARIANTS
- FIRST-EXCEEDING WINS (UPPER BOUND): the selection is the first record with threshold > key; records are checked low-to-high so the first hit is the tightest covering zone.
- LIST IS ASCENDING + TOP-TERMINATED: the thresholds increase and the final one covers the maximum key, so the linear scan always terminates with a valid pick (no off-list fallback needed).
- KEY MASKED TO LEGAL RANGE FIRST: the request is clamped (& $7F) before the scan -- 'better safe than sorry' -- so an out-of-range key cannot walk off the list.
- STRIDE BY RECORD SIZE: the scan advances by the fixed record size (here +6) per step; the threshold is at offset 0 of each record.
- TWO LISTS, COUNT-LOCATED SECOND: the partner oscillator's list starts at (firstListStart + Acount*recordSize); the count is read from the instrument header -- the two lists are independent key-splits sharing one instrument.
- THE PAYLOAD CARRIES A PER-ZONE PITCH OFFSET: each selected record contributes its own pitch offset (added to the played pitch), so a multisample can be tuned per zone (the wp_pitch field).

## EVIDENCE
NoteOn.aii: `lda Semitone+4,s / and #$7f` (mask), `ldy #0 / loopA: cmp [Awaveptr],y / blt gotA / iny x6 / bra loopA` (first topkey > key wins, stride 6), `gotA: tya / adc Awaveptr / sta Awaveptr` (point at the chosen record). The B list start is `Awaveptr + inst_Awavecount*6` (`lda [inst_ptr],y (Awavecount) / asl / +1,s -> len = count*6 / adc Awaveptr -> Bwaveptr`). The selected record's wp_pitch is added to the played pitch (`adc [Awaveptr],y (wp_pitch) / and #$7FFF / sta vcb_Apitch`); wp_addr/wp_size go to the DOC, wp_ctrl is the mode byte.

## PROVENANCE
GS/OS 6.0.1 Note Synthesizer Tool #25 NoteOn.aii (the A/B wave-list key-split scans) - Gus Andrade, J. William Mauchly (1986-87); (c) Apple 1986-1991. occ. 1. Behavior understanding; no Apple code copied. Sibling of prim.system.best_fit_rank + prim.system.sorted_index_bsearch (the 'choose-an-entry' family).
