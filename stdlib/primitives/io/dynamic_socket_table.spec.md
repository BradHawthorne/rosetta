# prim.io.dynamic_socket_table — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.dynamic_socket_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.dynamic_socket_table` — the DDP socket-listener table with dynamic-socket allocation

**TAGS:** `{level: structural, form: spec-only}` · domain `io`
**improvement:** none

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. The DDP socket → listener-routine table (`openskt`/
`closeskt`/`getlisten`).

- 128 socket slots (×4 bytes: a 24-bit listener routine address + an occupied bit in the high word).
- **Well-known** sockets ($01-$7F) are opened by explicit number (error `socketopen` if already occupied).
- **Dynamic** sockets ($80-$FE) are allocated by a rotating index scan from `lastIndex` (round-robin, wrapping at
  127), returning the first free slot (`tablefull` if none).
- `getlisten(socket)` returns the listener address in (Y,X) or NIL (Z set) if the slot is empty; the high "occupied"
  bit ($8000 OR'd into the stored high word) distinguishes a registered NIL from an empty slot.
- Socket 0 and socket $FF are invalid (`badsocket`).

**INVARIANTS (full):**
- (i1) The occupied flag is the high bit of the listener's stored high word (so a routine at bank ≥ $80 still reads
  as occupied; the address is masked to 24 bits on use).
- (i2) Dynamic allocation is round-robin from `lastIndex` (not lowest-free) — spreads socket reuse.
- (i3) Sockets $00 and $FF fail `checkvalidtype`; the valid range is $01-$FE.
- (i4) This is the DDP-layer demux table; it is DISTINCT from the LAP `protTable` (the 8-entry LAP-type→handler
  table with a catch-all, `FindProt`) — both are "id → handler" tables but at different layers.

**EVIDENCE:** `ApTalk.aii` — `openskt`/`closeskt`/`getlisten`/`ddpcheckskt`/`checkvalidtype`; `listentable`/
`dynamtable`/`lastIndex`. (LAP layer counterpart: `FindProt`/`protTable` in `lap_includes.aii`.)

**LAYER-2 (impl form):** `spec-only`/`asm` (a structural table). install: `wrap-forward`.

---

## PROVENANCE
GS/OS 6.0.1 gsos.drv.atrom (owned-redrawn, no Apple code copied). occ. 1.
