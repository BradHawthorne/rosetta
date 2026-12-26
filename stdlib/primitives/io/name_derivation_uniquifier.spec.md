# prim.io.name_derivation_uniquifier — CANONICAL SPEC (on-collision incrementing-suffix name uniquifier)

**CANONICAL PRIMITIVE:** prim.io.name_derivation_uniquifier
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 ATInit name registration (atinit.aii DeriveName/AddOne). Owned-redrawn. When registering a name in a namespace that requires uniqueness and the name is taken, derive the next candidate by appending/incrementing a numeric suffix, bounded by a retry cap. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A name (here an AppleTalk user/node name, a Pascal string) is registered; if the registry rejects it as a DUPLICATE, derive the next candidate and retry:

1. on the FIRST collision, append a numeric suffix to the base name ('Name' -> 'Name1'), growing the string by one char (respecting the max length).
2. on each subsequent collision, INCREMENT the suffix as a decimal number embedded at the string's tail: increment the last digit; on a 9->0 carry (the digit was ASCII '9'->':' detected, reset to '0' and carry into the previous digit), ripple the carry left; when crossing 9->10 (a single '9' to '10') grow the string by one char.
3. a special marker convention: a name ending in '>' (the NoNamer flag) keeps the '>' as the LAST char and inserts the number BEFORE it (the suffix is interior, the marker stays terminal).
4. cap the retries (here 99): after the cap, give up with an error (no infinite loop).

The suffix arithmetic is done in-place on the Pascal-string body (length byte at [0], chars after); the NoNamer '>' case decrements the working index by one so the digit lands before the marker.

## DATA MODEL

- the name buffer (Pascal string: length byte + chars, max NameLen=31).
- DeriveCnt: the collision counter (capped at 99).
- NoNameFlag: set if the name ends in '>' (suffix goes before the marker).

## INVARIANTS

- the derivation is DETERMINISTIC + MONOTONE: each collision yields a strictly different, lexically-increasing candidate (Name1, Name2, ... Name10, ...).
- the suffix respects the max name length (it grows the string only if room).
- the carry ripples correctly across decimal digit boundaries (9->10, 99->100) — it is decimal increment on ASCII digits, not binary.
- a terminal marker ('>') is PRESERVED at the end; the suffix is inserted before it.
- the retry is BOUNDED (99) — a saturated namespace fails rather than loops forever.

## EVIDENCE

atinit.aii: DeriveName's DeriveCnt cap (cmp #99 -> sec/give-up); AddOne's first-collision append ('Name'->'Name1') with the length grow (inc UserName); the 9->'0' carry ripple (cmp #$3A '0'-overflow detect, reset to '0', dex, inc previous); the NoNameFlag '>' handling (ldx UserName; lda UserName,x cmp #'>' -> dex so the digit precedes the marker). The DN1..DN4/AO1..AO6 structure is the decimal-suffix increment.

## PROVENANCE
Mark Day (MSD), Richard B. Hoiberg (RBH), Greg Seitz, David A. Lyons (DAL), David Su (DES); Apple 1983-1993. Owned-redrawn; DES against public FIPS-46; no Apple bytes copied. occ. 1.
