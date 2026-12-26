# prim.io.compare_table_matcher - CANONICAL SPEC (structural / offset-table record matcher)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Match an arriving record (a received packet) against the nodes of a list by comparing a CALLER-SELECTED SUBSET of fields, where the subset is described by a TABLE OF BYTE OFFSETS (not code). The table lists, in order, the offsets (relative to a fixed layout base) of the fields that must be equal; the matcher walks the list (via the reentrant list manager), and for each node compares packet[offset] to node[offset] for every offset in the table -- any mismatch rejects the node, all-match accepts it (and publishes the node pointer). A MOVE variant uses the SAME table to COPY the selected fields from the packet into the matched node instead of comparing (initialize a node's key fields from a packet in one table-driven pass).

Two refinements make it general:
1. A SOURCE-SWITCH SENTINEL. The arriving record spans two physical buffers at different addresses (here a LAP/DDP header in one place and an ATP header in another). The offset table can contain a SENTINEL value (high-bit-set / a specific marker) that does not name a field but SWITCHES which source buffer subsequent offsets read from. So one table compares fields drawn from two non-contiguous header regions as if they were one logical record. (A separate end-sentinel, $FF, terminates the table.)
2. A SKIP value (offset 0 / a don't-care) lets the table align with a fixed record layout while ignoring leading fields that need not match -- the compare starts at a fixed field (e.g. the source-socket) and the table's leading zeros skip the bytes before it.

The result is published the way the list manager expects: on a match the node pointer is stored to the shared command pointer and a found flag is set; the carry tells the list manager to stop.

## DATA MODEL
- the compare table: a byte array of {offset | skip(0) | source-switch-sentinel | end($FF)}, in the SAME bank as the code (assumed by the reader).
- two (or more) source buffers for the arriving record + a current source selector toggled by the sentinel.
- the list (walked by the reentrant manager), the link offset, a found flag, and a move/compare mode flag.
- the comparison base (the fixed offset, e.g. source-socket) from which the table's offsets are measured.

## INVARIANTS
- THE TABLE IS DATA, THE COMPARE IS GENERIC: which fields define a match is a byte table, not branching code; the same matcher serves request/response/cancel/attach/add/release matches by swapping the table. (Seven distinct tables drive it here.)
- TABLE ORDER MIRRORS THE RECORD LAYOUT: the offsets are measured from a fixed base and listed in layout order; leading zeros (skip) align the table to the first field that matters.
- THE SENTINEL SWITCHES SOURCE BUFFERS MID-TABLE: a high-bit/marker entry retargets subsequent offsets to the other header buffer, so a logical record split across two physical buffers is matched by one table. The end-sentinel ($FF) is distinct and terminates.
- COMPARE AND MOVE SHARE THE TABLE: the move-mode flag turns each comparison into a store, so the same offset table that MATCHES a packet to a node can INITIALIZE a node's key fields FROM a packet -- guaranteeing the match keys and the stored keys are identical by construction.
- A MISMATCH REJECTS EARLY: the first unequal field abandons the node (continue to the next); only an all-fields-equal node is accepted, its pointer published, and the walk stopped.
- 8-BIT FIELD COMPARES, FORCED V-FLAG FOR SOURCE SELECT: the field compares are byte-wide; the source-switch uses the processor V flag as the current-source selector (a deliberate, documented use of an unrelated flag as a 1-bit mode).

## EVIDENCE
looklist (atp_includes.aii): `pla (compare-table addr)/sbc #sdrsp_sskt/sta R0` (base the table at the first compared field), runs listmanager with lookspcl. lookspcl: `ldy #sdrsp_sskt-1 ... lda [R0],y/beq looksp1 (skip 0)/bpl checkvbit (real index)/inc a/beq found (was $FF, all passed)/.../rep #vbit (clear v = switch to atp source)`; then `lda [laphead],y/bvs goodguess/lda atpheader,y` (the two-source select via V); `ldx moveflag/beq compare/sta [curr],y (move) ... cmp [curr],y/beq looksp1 (match)`. The tables rsptable/rspcbtable/canceltable/attachtable/addtable/reltable/grqtable are byte arrays of offsets ending in $ff, with $82 = the atp-source-switch marker. listmove sets moveflag for the copy variant.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
