# prim.io.cmd_shape_table — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.cmd_shape_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** A per-command descriptor table that encodes, for each command code, BOTH the expected
parameter count AND a behavior bit (here: "this command also sends a data packet") in a single byte:
low bits = parm count, MSB = has-data-to-send. The front door uses it twice: to VALIDATE the caller's
parameter count against the command's required count (mismatch → BadPCnt), and to decide whether a data
packet must follow the command packet (the MSB drives the SendData step). A companion direction word
(`CmdXfrDir`) encodes per-command transfer direction as a rotated bitmap.

**DATA MODEL.** `PARMCTAB` (one byte per command 0..D: `%S0000PPP` where S=send-data, PPP=parm count,
e.g. write=`%10000011`, status=`%00000011`, format=`%00000001`); SPcmdcnt=13 (valid range gate);
`CmdXfrDir`($1EFC) the rotated direction bitmap.

**INVARIANTS.**
- the parm-count field (low 7 bits, MSB masked) is compared to the caller's supplied count; any mismatch
  is rejected BEFORE dispatch (BadPCnt) — the table is the single source of per-command arity.
- the MSB is the has-data flag consulted to gate the second (data) packet send; it is masked off for the
  count compare (`AND #$7F`).
- only command codes 0..SPcmdcnt-1 are valid (`CPX #SPcmdcnt / BLT`); out of range → BadCmd.

**EVIDENCE.** PARMCTAB in C5XXcode with the documented per-command bit layout; the front door's
`AND #$7F / CPY Unit / BNE ErrorHitch` count check and the `BPL noxtrasend` has-data branch; the
SPcmdcnt range gate. This is the DATA companion to `prim.io.call_dispatch` (the dispatch jumps; this
table validates+shapes). Recognized as adjacent to `prim.io.cmd_shape_table`-style arity tables but
the SEND-DATA-in-MSB packing is the distinctive bit.

**PROVENANCE.** GS/OS 6.0.1 SmartPort `C5XXcode.aii` PARMCTAB + `smartdrvr.aii` front door
(Michael Askins 1985). occ. 1. MODE-S, owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
