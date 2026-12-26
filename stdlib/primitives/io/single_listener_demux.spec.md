# prim.io.single_listener_demux — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.single_listener_demux`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Rather than post one outstanding receive per session/connection, the
protocol keeps exactly ONE pending GetRequest on the listener socket and DEMULTIPLEXES every inbound packet to
its session by matching fields in the packet (session ref + net/node). The single completion routine (1)
identifies the target session (by ref + net+node match), (2) routes by the inbound packet's command
(write-data / close / attention), (3) services it, and (4) UNCONDITIONALLY re-issues the same GetRequest so a
listener is always active. This bounds outstanding receives to one regardless of session count.

**DATA MODEL.** one shared `grqparm` GetRequest block (getrq_user = session ref + command + seqnum,
getrq_snet/snode = source). The completion `grqcomp` re-issues `grqparm` on EVERY exit path (`grqexit`).

**INVARIANTS.**
- Exactly ONE GetRequest is outstanding; it is re-issued on every completion path (even error: `grqexitrel`
  releases the response control block then re-issues).
- Session identification is by ref + net + node (a ref alone is not unique across nets) — `grqsessionmatch`
  confirms the network too (`donetmatch`).
- The command demux (writedata/closesession/attention) routes to the right per-session handler.
- Re-issue is UNCONDITIONAL so a dropped listener never starves the connection.

**EVIDENCE.** ASP `grqcomp`: `grqsessionmatch` (ref then `donetmatch` net+node), command switch
(`cmp #writedata`/`cmp #closesession`/`cmp #attention`), and the `grqexit` tail always
`ldx #grqparm / jsl RamDispatch` to re-issue. PAP `pgrqcomp` is the same pattern for printer connections.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
