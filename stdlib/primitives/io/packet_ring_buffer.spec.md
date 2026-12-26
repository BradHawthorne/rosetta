# prim.io.packet_ring_buffer - CANONICAL SPEC (structural / wrap-around packet pool)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A producer/consumer buffer for variable-length packets carved out of ONE fixed contiguous memory region (here in bank-$E1 language-card RAM), where the producer (the receive ISR) writes the next packet and the consumer (the dispatcher) reads/frees the oldest, with the region used as a WRAP-AROUND ring. Each packet is a self-describing record: a NEXT link (to the following packet's base, or 0 if none yet), a length, a checksum, the LAP/transport header bytes, and the data. Three pointers track the ring:
- curWBuf: the buffer currently being written (the producer's slot).
- curRBuf: the oldest unread buffer (the consumer's slot).
- curEnd: the high-water mark of allocated region; advanced past each completed packet, wrapped back to the region base when it would pass the region top.
A single TRAILING flag records whether the write pointer has wrapped ahead of the read pointer (write region precedes read region in address order) -- the over/underflow discriminator.

PRODUCE (NewPacket, after a frame is received into the current write buffer): compute the packet length from where reception stopped minus the data base; stamp length/checksum/header into the record's fields; advance curEnd past this packet (+MaxSize); if curEnd passes the region top, wrap it to base and SET trailing. Then SetWNext: if trailing AND curEnd has caught up to curRBuf, the ring is FULL -> set this buffer's next = 0 and curOffset = 0 (a sentinel that tells the receiver to DROP further packets rather than overwrite unread ones); else link curWBuf->next = the next slot, make that the new curWBuf, clear its next (empty), and reset curOffset to the data start.

CONSUME + FREE (FreeBuf): advance curRBuf to curRBuf->next; if next wraps below curRBuf (we wrapped to the region beginning) clear trailing; if curOffset was the full-sentinel (0), try to re-establish a write buffer (SetWNext) now that space freed. The dispatcher reads the oldest packet (curRBuf) and FreeBuf's it.

The FULL POLICY is DROP-NEWEST (refuse to accept a new packet when the ring is full) -- chosen so a stuck consumer can never corrupt an unread packet; the receiver simply does not arm storage (curOffset=0) until a free occurs.

## DATA MODEL
- one fixed region [Base, Base+N*MaxSize) in a chosen bank.
- per-packet record: {next:word, len:word, cksum:word, header bytes (dest/src/type), data...}.
- curWBuf / curRBuf / curEnd (word pointers within the region) + curOffset (offset to the data field, or 0 = full-sentinel) + trailing (bool: write wrapped ahead of read).
- MaxSize (the per-packet slot stride) + MaxData (the payload cap).

## INVARIANTS
- ONE REGION, WRAP AT THE TOP: curEnd advances by MaxSize per packet and wraps to Base when it would pass the top; the region is reused circularly, not grown.
- TRAILING DISCRIMINATES FULL FROM EMPTY: with curWBuf and curRBuf as bare pointers, full and empty look identical; the trailing flag (set on write-wrap, cleared on read-wrap) is what tells 'write ahead of read' from 'read ahead of write'. SetWNext checks trailing && curEnd>=curRBuf for full.
- FULL => DROP, NEVER OVERWRITE: when full, curOffset is zeroed; the receiver tests curOffset and refuses to store (the GWS 2/10/88 fix: don't accept-then-discard, which had lost the needData reset). An unread packet is never clobbered.
- THE NEXT LINK IS THE QUEUE: the dispatcher follows curRBuf->next; a nonzero next-high-byte means a packet is waiting. The producer links each completed packet into this chain.
- CUROFFSET IS BOTH THE WRITE CURSOR AND THE FULL SENTINEL: nonzero = the data-field offset to write into; zero = ring full / do not store. Overloading is deliberate and load-bearing.
- THE RING LIVES IN A FIXED BANK WITH THE LC SWITCHED: the buffers are in language-card bank-2 RAM ($E1...); producer and consumer both bracket the LC bank switch so the region is addressable.

## EVIDENCE
lapresetinit/LAPInit set `curEnd=Base+MaxSize`, `curWBuf=curRBuf=Base`, `curOffset=-(MaxData+2)`, `stz buf_next`. NewPacket computes `buf_len = (Y - curOffset)`, stamps buf_cksum/buf_dest/buf_type, `curEnd += MaxSize; bmi OK; lda #Base+MaxSize/sta curEnd/inc trailing` (wrap+set trailing). SetWNext: `lda trailing/beq NotTrail/ldy curRBuf/cpy curEnd/bcs NotTrail` then full path `stz buf_next/stz curOffset`; else `curEnd-MaxSize -> buf_next/curWBuf`, `stz buf_next`, `curOffset=-(MaxData+2)`. FreeBuf: `ldy buf_next/cpy curRBuf/bcs NotWrap/stz trailing`, `sty curRBuf`, `ldy curOffset/beq SetWNext`. The drop-newest is the curOffset=0 test in RecvPacket/PacketIRQ.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 2. FOLDS `wraparound_packet_ring` — the gsos.drv.atrom re-mint of this SAME LAP received-packet ring (the atrom IS the AppleTalk toolset; byte-identical lapresetinit/NewPacket/SetWNext/FreeBuf + the curWBuf/curRBuf/curEnd/curOffset/trailing model), merging its CRC-fold + zero-length-BDS-skip invariants (PASS-2 dedup-sweep, 2026-07-06).
