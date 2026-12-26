# prim.io.atp_bds_chunker — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.atp_bds_chunker`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** AppleTalk Transaction Protocol (ATP) carries at most one quantum (≤
`maxcmdsize` bytes, 8 buffers max) per request; a larger transfer is split across an array of Buffer
Descriptor Structures (BDS). The chunker walks the user's {bufferLen, bufferPtr} and emits up to 8 BDS
entries, each `{bufsize:word, bufptr:long, userbytes:4, actlen:word}` (12-byte stride), sizing each at
`maxcmdsize` until the remainder fits, advancing the buffer pointer per chunk. It then sets the request's
buffer-count and a per-count BITMAP (`bitmaptable[n] = (1<<n)-1`, i.e. $00/$01/$03/$07/$0F/$1F/$3F/$7F/$FF —
the low-n-bits-set ATP retry bitmap). On reply it sums each BDS `actlen` (high bit = error/overflow) to
recover the total received length.

**DATA MODEL.** BDS entry = `{bufsize:w, bufptr:l, user:4, actlen:w}` (12 bytes). `maxcmdsize`=578 (ASP),
quantum bitmap LUT = `{$00,$01,$03,$07,$0F,$1F,$3F,$7F,$FF}` indexed by buffer count. `findbdslen` sums actlen,
sets carry on a high-bit (overflow) entry.

**INVARIANTS.**
- Each BDS ≤ maxcmdsize; the LAST chunk carries the remainder; ≤8 buffers total (the ATP limit).
- The bitmap is `(1<<count)-1` — buffer N's bit set means "expect/got buffer N"; the LUT encodes it.
- `findbdslen` treats a high-bit actlen as an error but STILL adds the received amount (partial recovery).
- A zero-length transfer still emits one BDS (always at least one buffer — `usea` special case).

**EVIDENCE.** ASP `setupreply`/`setreplybuf`/`findbdslen` + `bitmaptable DC.B $00,$01,$03,$07,$0f,$1f,$3f,
$7f,$ff`; ZIP/PAP request blocks all carry the same 12-byte BDS shape (`DC.W bufsize / DC.L bufptr / DC.B
user×4 / DC.W actlen`).

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
