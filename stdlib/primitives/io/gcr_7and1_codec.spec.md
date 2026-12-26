# prim.io.gcr_7and1_codec — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.gcr_7and1_codec`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Transmit/receive an arbitrary byte buffer over a self-clocking serial
disk link (IWM/CBus) where every wire byte must have its MSB=1 (the "start bit" that keeps the data
self-synchronizing) — so the 8th data bit of seven payload bytes is hoisted out and sent as ONE extra
"topbits" byte, the **7-and-1 group code**. ENCODE: split the buffer into groups of 7; for each group
emit a leading `topbits` byte carrying the 7 MSBs (bit pattern `1 d0 d1 d2 d3 d4 d5 d6`), then the 7
payload bytes each `ORA #$80`. A leading short run of `oddbytes` (buffer length MOD 7) is sent first
with its own `tbodd` topbits byte. DECODE: read the topbits byte, split it into two 4-bit table indices,
and for each of the 7 payload bytes `EOR` the byte read with a SHIFT-table entry (`SHIFT1..SHIFT4`,
indexed by the topbits nibble + a sub-index) to re-OR its true MSB back in. A running 8-bit XOR
**checksum** accumulates over the *MSB-restored* bytes; the trailing 2-byte checksum is sent split
(`c7 c6 c5 c4 c3 c2 c1 c0` → two FM bytes `1 c6 1 c4 1 c2 1 c0` and `1 c7 1 c5 1 c3 1 c1`) and on receive
the two are AND-merged and EOR'd against the running checksum (zero == good). A 5-byte reverse-sent
`SYNCTAB` preamble + a `PACKETBEG` mark front the packet; a `PACKETEND` mark closes it.

**DATA MODEL.** `buffer`/`buffer2` (DP long ptrs, payload + groups-of-7 cursor); `grp7ctr` =
len DIV 7; `oddbytes` = len MOD 7; `topbits`/`tbodd` (the hoisted-MSB carriers); `next1..next7`
(the 7-byte send pipeline); `checksum` (running XOR); `SHIFT1..SHIFT4` (4×16 MSB-recombine LUTs, page-safe);
`PREAMBLE`/`SYNCTAB` (sync); marks `PACKETBEG=$C3`/`PACKETEND=$C8`/`CMDMARK=$80`/`STATMARK=$81`/`DATAMARK=$82`.

**INVARIANTS.**
- every wire byte has MSB=1; the 8th bit of 7 payload bytes lives in the group's topbits byte (so a group
  is 8 wire bytes for 7 data bytes — the "7-and-1").
- the SHIFT tables MUST NOT straddle a page boundary (indexed `>shift1,x` decode in a cycle-tight loop) —
  a page-cross adds a cycle and breaks the byte-cell timing.
- the checksum is XOR over MSB-RESTORED bytes (the EOR #$80 before EOR checksum on send; the reunite-then-
  EOR on receive); receive success ⇔ final checksum == 0 (csumerr otherwise).
- the leading `oddbytes` short group is sent/received BEFORE the groups-of-seven; its topbits (`tbodd`) is
  built MSB-first with a final `SEC; ROR` to set the wire start bit.
- a packet must be framed PACKETBEG…PACKETEND; a missing end mark = `nopackend` ($20), regardless of checksum.

**EVIDENCE.** The encode (`SOB3`/`START` 7-byte pipeline) and decode (`START35` 7-byte unroll) are exact
inverses sharing the `topbits` model and the SHIFT-table MSB carrier; the divide-by-7 (CANDIDATE 7)
EXISTS solely to compute grp7ctr/oddbytes for this codec; the checksum prepass (PreCheck) and the on-the-fly
receive checksum agree by construction (XOR is order-independent over restored bytes). This is the Apple
"GCR 6-and-2 / disk group-code" family specialized to a byte-serial link. Dated: 30-Jan-85 MSA
"Fix checksum to include MSBs of overhead" — the overhead bytes (IDs/type/len) are in the XOR too.

**PROVENANCE.** GS/OS 6.0.1 SmartPort `smartdrvr.aii` SendOnePack/ReceivePack/PreCheck/DetTopBits +
`C5XXcode.aii` SHIFT/SYNC tables (Michael Askins 1985, Ray Montagne, John Arkley). occ. 1 (within-file the
encode+decode+prepass = 3 textual instances of the 7-and-1 model). MODE-S, owned-redrawn.

## LAYER-2 IMPL — `io/gcr_7and1_codec.macros.asm` (asm; on demand)
`_GCREncodeGroup`/`_GCRDecodeGroup` + `_GCRChecksum` macros parameterized by group size (7) and the
SHIFT-table base; the cycle-tight inner I/O is `prim.io.req_bsy_handshake`'s WritIWM/RdIWM.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
