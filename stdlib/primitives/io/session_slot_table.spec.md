# prim.io.session_slot_table — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.session_slot_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** A connection-oriented protocol holds N concurrent sessions in a fixed-slot
table (ASP: `maxaspsessions`=8). Each slot is a 4-byte `{recPtr:word, flag:word}` entry terminated by an
`endtable` ($FFFF) sentinel; the flag's HIGH byte is a tri-state marker — `itemfree`($0000) / `iteminuse`
($0100, opening) / `itemopen`($0200|sessionNum). `findfree` scans for a zero flag; `sessionmatch` validates a
user session number (1..N) by bounds-check + ×4 index + `itemopen` marker test; `settable` writes the marker.
The slot's `recPtr` points to a SESSION RECORD pre-allocating the protocol's per-session machinery (the 5 ATP
request parmlists: open/close/cmd/write/tickle + a timer + sequence number + the user attention routine).

**DATA MODEL.** slot = `{recPtr:w, flag:w}`, 4-byte stride, $FFFF sentinel. flag hi-byte markers
free/inuse/open. session record (srec) layout: `oreq/creq/cmdreq/wreq/wreply/treq/creply/timer/sss/seqnum/
usersesnum/ocmdlist/attention/ccmdlist/cmdcmdlist/wcmdlist/tableaddr`. user session# = (slotAddr -
tableBase)/4 + 1.

**INVARIANTS.**
- Index range is 1..N (0 reserved); `sessionmatch` rejects 0 and ≥N. The ×4 stride + base-subtract recovers
  the index (it folds into `bounded_table_lookup`).
- The flag HIGH byte is the marker; the LOW word can hold the session number while open (`itemopen | sessNum`).
- The session record OWNS its request parmlists (pre-built at table init), so a call never allocates mid-flight.
- A free slot's record is reset on init AND on `closeconnection` (symmetric).
- The sentinel ($FFFF) bounds every scan — no count needed.

**EVIDENCE.** ASP `spinit`/`zerotable` (clear to endtable), `sessiontable`/`statustable`; `sessionmatch`
(dec/bmi/cmp #maxaspsessions/asl asl/cmp #itemopen); `findfree` (scan high word for zero or endtable);
`settable`; the `srec_*` equates; `getsessnum` ((tableaddr-base)>>2 +1).

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
