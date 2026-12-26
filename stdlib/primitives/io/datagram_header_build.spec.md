# prim.io.datagram_header_build - CANONICAL SPEC (structural / datagram header + socket demux)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
The datagram-delivery layer between the link layer and the upper protocols: build an outgoing datagram by choosing a header FORM based on destination locality, prepend the header to a caller's scatter/gather payload list, and on receive, demux an incoming datagram to a registered SOCKET LISTENER. Three parts:

BUILD (write a datagram):
- Choose the header form by LOCALITY: if the destination network is 0 (local) or equals our own network, use the SHORT header (no network fields, smaller max size); otherwise use the LONG header (full source/dest network + node + socket, larger max size). The short header omits the network numbers because they are implied.
- Fill the header fields from the caller's command list (dest net/node/socket, source socket, protocol type), byte-swapping the length field (the on-wire convention is opposite the host's). Optionally compute the rotate-add checksum over the header + payload.
- Choose the FIRST-HOP destination: if we have no network number yet, send to the destination node directly; if the destination is on another network, send to a BRIDGE (router) node (error if no bridge is known); else the destination node on our net.
- Prepend the header as the first entries of the write scatter/gather list (a WDS: a list of {length, pointer} fragments terminated by a sentinel), walk the list accumulating the total length, enforce the per-form maximum size, and hand the whole list to the link layer for transmission.

DEMUX (receive a datagram): the link layer dispatches by protocol type to the short or long datagram handler. The handler validates the header-claimed length against the actual packet length, reads the header into a fixed location, NORMALIZES a short datagram into LONG form (fill the implied network=0 and the socket/protocol fields) so all upper layers see one canonical form, FILTERS (wrong network -> reject unless our-net-is-0; not our node and not broadcast -> reject; socket 0 -> reject), looks up the destination socket in the listener table, and if a listener is registered, transfers control to it (passing the packet).

SOCKET-LISTENER TABLE: a fixed array (here 127 slots x {listener-address}) indexed by socket number; well-known sockets are claimed directly, dynamic sockets are auto-allocated by scanning for a free slot. Open registers a listener, close frees the slot, get-listener returns the address (zero flag if none).

## DATA MODEL
- the two header forms (short: len/cksum/dest-socket/src-socket/protocol; long: + src/dest network + node) with their max-size caps.
- the WDS: a {length:word, pointer:long} fragment list ending in a $FFFF sentinel; the header is prepended as the first fragment.
- the socket-listener table: socket# -> listener address (+ an occupied bit); the dynamic-socket allocation cursor.
- our network number, our node, the known-bridge node; the broadcast node ($FF).

## INVARIANTS
- LOCALITY CHOOSES THE HEADER FORM: dest-net 0 or == our net -> short header; else long. The short form omits network fields (implied). Building the wrong form for the locality mis-sizes the packet.
- FIRST HOP: NODE / BRIDGE / DIRECT BY REACHABILITY: on-net -> the dest node; off-net -> a bridge (error if none known); no-net-yet -> the dest node directly. Off-net with no bridge is a hard 'no route' error.
- ON-RECEIVE, NORMALIZE SHORT TO LONG: a short datagram is expanded to the long layout (network=0, socket/protocol filled) BEFORE dispatch, so every socket listener sees one canonical header. This is the load-bearing simplification for the upper layers.
- FILTER BY NET/NODE/BROADCAST/SOCKET BEFORE DISPATCH: reject wrong-network (unless our net is 0 = wildcard), not-our-node-and-not-broadcast, and socket-0 packets before reaching a listener; only a packet for a registered socket is delivered.
- THE LENGTH IS BYTE-SWAPPED ON THE WIRE: the header length field is stored big-endian (opposite the 65816); build and receive both swap. The header-claimed length is validated against the actual received length (checkLength) to reject malformed packets.
- DYNAMIC SOCKETS ARE AUTO-ALLOCATED FROM A SCAN: a request for a dynamic socket scans the table for a free slot (above the well-known range); a well-known socket claims its fixed slot; double-open is an error.
- THE HEADER PREPENDS THE WDS, MAX SIZE ENFORCED: the header is the first WDS fragment; the total length across all fragments is enforced against the form's max before transmit.

## EVIDENCE
DoWrtDDP (aptalk.aii): `ldy #CmDstNet/lda [databuf],y/beq wrtshort/cmp thisnet/bne wrtlong` (locality), `wrtshort: lda #5 ... maxDDPps` vs `wrtlong: lda #13 ... maxDDPp1`, `xba (reverse of 6502 convention)`; `wddp_0: lda thisnet/beq wddp_1a/ldx abridge/bne wddp_1b ... lda #nobridge` (first-hop). The WDS prepend: `lda #wddphead/sta [wdsadr],y` then the wddp_4 length-accumulate loop `cmp wdddpmax/blt ... lda #largeDDP`. ShortDDP/LongDDP: `jsr checkLength`, read header, `stz ddphead+ldsnet (short has zero net)`, filter `cmp thisnet/bne reject_1`, `cpx ournode/beq readddp/cpx #$FF (broadcast)`, `jsr getlisten/beq reject_2`, `jmp GoComp`. openskt: dynamic scan `ldx lastIndex/inx*4/cpx #127*4/bit dynamtable+2,x/bmi opnskt_1`. getlisten/ddpcheckskt index listentable by socket*4.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
