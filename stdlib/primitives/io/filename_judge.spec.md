# prim.io.filename_judge — CANONICAL SPEC (filename syntax validation + correction)

**CANONICAL PRIMITIVE:** `prim.io.filename_judge`
**TAGS:** `{level: manager, form: spec-only}`  (FST JudgeName behavior; asm/C impl on demand)
**DOMAIN:** `io/` (FST name handling)

> **MODE-S source-input distillation** of the AppleShare FST `JudgeName` (GS/OS 6.0.1). The value is the
> *correction algorithm* — how an FST validates a proposed name for ITS file system's syntax and returns a
> *fixed* name plus a flag word the UI can show. Re-authored, never byte-copied.

---

## ALGORITHM (language-neutral)

GS/OS asks an FST to **judge** a name the user typed: is it legal for this file system, and if not, what is
the closest legal name? The FST answers with (a) a human-readable **syntax-rules string**, (b) the **max
length** for the requested name kind, (c) a **corrected** name written back into the caller's buffer, and
(d) a **flags word** reporting what was wrong. The call is *incremental* by supplied-parameter count: a
caller may ask only for the rules string, or also the max length, or also the corrected name (see
`prim.io.pblock_field` `pcount` seam).

1. **Validate the kind.** The name kind (volume / directory / file) selects the rules. An out-of-range kind
   returns an invalid-parameter error before any work.
2. **Return the rules string** — always available: a pointer to a constant Pascal string describing the
   syntax ("names may contain any character except …; disk names up to N; file/folder names up to M").
3. **Return the max length** for the kind (e.g. 27 for a volume/disk name, 31 for file/folder).
4. **Check the result buffer size** — the buffer must hold the maximal name plus its two length words; too
   small ⇒ a buffer-too-small error (an off-by-small-size bug here is a classic correctness trap the
   original notes).
5. **Empty-name fixup** — an empty name becomes a single default character ("A") and the **syntax-error**
   flag bit is set.
6. **Illegal-character substitution** — scan the name bytes; replace each illegal character (NUL, the
   pathname separator ':') with a period and set the **invalid-characters** flag bit.
7. **Too-long truncation with an ellipsis** — if the name exceeds the kind's max length, keep the first
   *⌊max/2⌋* characters, insert ".." , then keep the last *(⌊max/2⌋ − 1)* characters so the corrected name
   is exactly the max length, and set the **too-long** flag bit. (The split keeps a recognizable head and
   tail rather than a blind front-truncate.)
8. **Return the flags word** (invalid-chars | too-long | syntax-error) if the caller asked for it.

## DATA MODEL

- **fileKind** — 1 = volume, 2 = directory, 3 = file (range-checked).
- **result buffer** — a GS/OS output-string buffer: a 2-word size/length prefix then the character bytes;
  the corrected name is written in place.
- **maxLen** — 27 (volume) or 31 (file/folder), derived from the kind.
- **flags** — bit15 invalid-characters, bit14 too-long, bit13 syntax-error (independent; any subset).
- **rules string** — a constant PString of human-readable syntax rules.

## INVARIANTS

- **The correction is always legal** — the returned name satisfies the file system's syntax (length ≤ max,
  no illegal characters, non-empty). Judge never returns an out-of-spec "fixed" name.
- **Flags are advisory, not fatal** — a corrected name + flags is a success (carry clear); only a bad kind
  or too-small buffer is an error (carry set).
- **The ellipsis truncation preserves head AND tail** — the visible identity of a long name survives.
- **Length math is buffer-checked first** — never write past the caller's result buffer (the size check in
  step 4 precedes any in-place edit).
- **Pcount-incremental** — return only as many of {rules, maxLen, name, flags} as the caller supplied slots
  for (the backward-compat seam).

## EVIDENCE

Distilled from `JudgeName.aii`: the kind range-check (`cmp #kMaxFileKind+1`), the always-returned `Syntax`
PString, the 27-vs-31 max via `dec my_store_type`, the buffer-size check (`sbc #4` then compare), the
empty→"A"+syntax-flag fixup, the NUL/':'→'.' scan setting bit15, and the head+".."+tail truncation
(`leftLen = max/2`, insert '..', copy the tail) setting bit14. The original's own change-log documents the
buffer-too-small and >3-kind fixes — evidence the invariants above are the load-bearing ones.

## PROVENANCE

GS/OS 6.0.1 AppleShare FST `JudgeName` — **Mark Day (MSD)**, with the buffer/kind fixes (MSD) and the 6.1
message wording change **David A. Lyons (DAL)**. occ. 1. MODE-S source-input distillation; no Apple code
copied.

## IMPL (LAYER 2) — ON DEMAND

- **`asm` (asmiigs):** the scan-and-truncate is a tight byte loop — a good asm kernel (`_JudgeName` taking
  the buffer pointer + kind, returning the flags word) when a name UI needs it on glass.
- **`c` (cciigs):** a portable `judge_name(kind, buf, maxlen) -> flags`, authored from
  this SPEC; the per-file-system rules become a small table so other FSTs (HFS, ProDOS) reuse the engine.
