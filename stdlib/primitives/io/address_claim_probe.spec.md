# prim.io.address_claim_probe - CANONICAL SPEC (structural / decentralized address acquisition)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Acquire a unique node address on a shared broadcast medium that has NO central address authority, by PROBE-AND-CLAIM: pick a candidate address, broadcast a probe asking 'is anyone using this?', and if the medium stays SILENT after several tries, claim the address; otherwise advance to the next candidate and repeat. The address space is PARTITIONED by role: a low range for ordinary (workstation) nodes and a high range for server nodes; the caller asks for a random workstation address (the typical case), a random server address, or supplies a starting address to search from.

CANDIDATE SELECTION:
- random workstation: draw a random byte, fold into the low range (1..127), skipping the illegal 0.
- random server: draw a random byte, fold into the high range (128..254), skipping the illegal 255.
- explicit: use the supplied address as the first candidate.

PROBE (TryNode): set the candidate as both our tentative source AND the probe's destination, program it as the hardware address filter, and send the probe (a LAP enquiry, Enq) MaxTries times. A workstation uses a SMALL try count, a server a LARGE one (a server must be more certain, as it persists). After each Enq, watch a flag (addrUsed) that the receive path sets if ANY packet arrives addressed to this candidate -- i.e. someone is already there. If addrUsed is ever set, the address is taken (return 'in use'); if it stays clear through all tries, the address is presumed free.

CLAIM: on a free candidate, set the address-valid flag (which gates packet acceptance -- the node refuses traffic until it has a valid address) and PERSIST the chosen address to non-volatile battery RAM (so the next boot reuses it, reducing churn). Return the claimed address.

ADVANCE on collision: increment the candidate, wrapping within its role partition (a workstation wraps 127->1, a server wraps 254->128, both skipping the illegal boundary value), and after a full sweep of the partition without success, give up (return the all-tried sentinel).

## DATA MODEL
- the two address partitions (low/workstation, high/server) with their illegal boundary values (0, 255).
- the random source (a seed-based generator); the per-role try counts (small for workstation, large for server).
- addrUsed (set by the receive path when a probe-addressed packet arrives), addrValid (gates traffic acceptance), the chosen address.
- the non-volatile store (battery RAM) the claim persists to.

## INVARIANTS
- SILENCE = FREE, ANY REPLY-TO-CANDIDATE = TAKEN: the address is claimed only if NO packet addressed to it arrives across all probe tries; a single such packet (addrUsed) means taken. The probe is the only evidence; there is no authority to ask.
- ROLE PARTITIONS THE SPACE: workstation addresses come from the low range, server from the high; the wrap on advance stays within the partition and skips the illegal boundary (0 / 255). Crossing partitions or claiming a boundary value is invalid.
- SERVERS PROBE HARDER: a server uses a much larger try count than a workstation because it persists its address and its absence is costlier; the count is role-derived.
- ADDRVALID GATES TRAFFIC UNTIL CLAIMED: the node refuses to accept/answer packets until addrValid is set by a successful claim; an unclaimed node is silent on the wire (so it cannot itself answer another node's probe and cause a false 'taken').
- THE CLAIM PERSISTS TO NON-VOLATILE STORE: the chosen address is written to battery RAM so subsequent boots reuse it (stability), via the standard BRAM accessor.
- A FULL SWEEP WITHOUT SILENCE FAILS CLEANLY: after trying every candidate in the partition, return a defined 'no address' sentinel rather than looping forever.
- THE PROBE IS A MAC ENQUIRY, ANSWERED BY THE TARGET: the probe reuses the link layer's Enq/addr-filter path; a node owning the address answers (Ack), tripping addrUsed at the prober.

## EVIDENCE
NewNode (lap_includes.aii): `inc A/bne NNNotServer` (255 = server: `jsr Random/lda seed+1/ora #128/cmp #255/bne.../dec A`); `dec A/bne NNTryNode` (0 = workstation: `jsr Random/and #127/bne...`). NNTryNode: `jsr TryNode/bcs NNNextNode/sta addrValid` then `WriteBParam` (persist). NNNextNode: `inc A/cmp #255/bne.../lda #128` (server wrap), `cmp #128/bne.../lda #1` (workstation wrap), `dex/bne NNTryNode` (127-sweep) else `lda #$FF` (give up). TryNode: `ldx #120 ... bmi Server/ldx #20` (server vs workstation tries), `sta dest/sta source`, program the SCC address register, `lda #LAPEnq/sta lapType`, `stz addrUsed`, loop `jsr XmitPacket/lda addrUsed/beq NotClaimed/sec/rts` (used) else `dex/bne TNLoop/clc` (free).

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
