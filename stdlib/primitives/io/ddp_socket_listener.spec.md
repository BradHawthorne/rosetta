# prim.io.ddp_socket_listener — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.ddp_socket_listener`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** The lowest AppleTalk datagram layer (DDP) is used directly via a socket: a
listener routine is bound to a numbered socket (DDP OpenSocket cmd $0B with a listener address). When a
datagram arrives the listener (1) reads the source net/node/socket + DDP type from the incoming command list,
(2) reads the datagram payload (DDP ReadBuffer cmd $08, with a purge-after flag), and (3) for a request it
matches/transforms the payload and SENDS a reply datagram (DDP SendDatagram cmd $0D) back to the source,
filling the send parms from the captured source address. The Echo protocol is the canonical instance: read a
type-4 echo packet, flip the request byte (1→2 = reply), send it back.

**DATA MODEL.** DDP commands: OpenSocket $0B {socket, listenerAddr}, ReadBuffer $08 {maxlen, bufptr,
purgeFlag, actlen}, SendDatagram $0D {checksumFlag, destNet/Node/Skt, srcSkt, ddpType, sendBDS}. The listener
runs in interrupt context (saves a zp byte, sets the $E1 globals high byte for [cmdlist] access).

**INVARIANTS.**
- The listener is bound to a socket and entered with the incoming command list addressable via a high-byte
  set ($E1 globals); it saves/restores the zp byte it borrows.
- The reply's destination is filled from the CAPTURED source address (net/node/socket) of the request.
- The echo specialization checks DDP type (=4) and the request byte (=1) before reflecting (1→2); anything
  else is ignored (`noecho`).
- The read uses a purge-after flag so the datagram buffer is released after reading.

**EVIDENCE.** ATPatch `echoinstall`/`echolisten`: `eopenskt DC.B $00,$0b... DC.B 4 ;echo skt DC.L echolisten`;
`edordbuf` ($08 read, purge), `eddpsend` ($0d send), the type-4 + request-byte-1 check, `inc a` (1→2 reply).

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
