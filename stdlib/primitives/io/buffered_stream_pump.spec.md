# prim.io.buffered_stream_pump — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.buffered_stream_pump`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** A byte stream feeding an asynchronous packetized transport (RPM chars →
PAP writes) is buffered through a ring of fixed-size linked packet buffers split into an AVAILABLE list and an
in-flight (OUT) list. A char appends to the CURRENT buffer (each buffer has a 2-word link prefix + a length);
when the current buffer fills, it is queued for transmit (`packetout`) and the next available buffer is
grabbed (`nextpkt`); if none is current, an OVERFLOW char is stashed for the next buffer. The transmit
completion (`packetcomp`) returns the freed buffer to the available list and, if a buffer is waiting in the
OUT list, sends it. Buffers are heap-allocated NewHandle blocks (count = configured nbufs), disposed via the
owner ID on close.

**DATA MODEL.** buffer = `{link:long, length:word, data[maxwrite]}`. `availhd`/`outhd` = list heads.
`currbuf` = active write buffer. `ovflwch` = stashed overflow char + a high-byte flag. `writeready` = "can
accept more" flag. `idtag` = the memory-owner ID for bulk DisposeAll.

**INVARIANTS.**
- A char always lands in `currbuf`; a full buffer is queued and the next available grabbed atomically (under
  RamForbid).
- If no current buffer, the char is stashed as `ovflwch` (with a high-byte present-flag) and inserted when a
  buffer frees.
- The completion recycles the freed buffer to `availhd` and pulls the next from `outhd` if any (in-order send).
- `writeready` reflects buffer availability; the firmware status synthesis reads it (see
  cn_firmware_vector_capture).
- All buffers share an owner ID (`idtag`) so close disposes them in one DisposeAll.

**EVIDENCE.** RPM `bufferchar`/`packetout`/`nextpkt`/`packetcomp`: the avail/out linked lists, `ovflwch`
stash, `writeready` gating, the NewHandle loop (idtag-owned) in `startopen`, DisposeAll in `rpmclosecomp`.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
