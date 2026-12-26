# prim.system.byte_sex_field_swap — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.byte_sex_field_swap`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.system.byte_sex_field_swap -- CANONICAL SPEC (the Mac<->native big-endian field byte-sex converter)

**CANONICAL PRIMITIVE:** `prim.system.byte_sex_field_swap`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Advanced Disk Utility Utils.pii. Owned-redrawn.
> The 65816 is little-endian; the Apple Partition Map, the Driver Descriptor Map, and HFS are big-endian Mac
> format. EVERY multi-byte field crossing that boundary passes through a byte-sex swap: reverse the 4 bytes
> of a long (or the 2 bytes of a word). The single load-bearing cross-format primitive of IIGS<->Mac disk
> interop. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

- LONG swap: given a 32-bit value, produce a value whose byte order is reversed (b0<->b3, b1<->b2). The Pascal source does it via a byte-addressable union (`temp.b4 := a.b1; temp.b3 := a.b2; temp.b2 := a.b3; temp.b1 := a.b4`); the 65816 form is two `xba`-and-swap-words: swap the bytes of each 16-bit half (xba) then swap the two halves -- four bytes reversed.
- WORD swap: given a 16-bit value, swap its two bytes (a single `xba`). The Pascal does `temp.b2 := a.b1; temp.b1 := a.b2`.

The converter is symmetric (swap is its own inverse) -- the SAME routine converts native->Mac (on write/author) and Mac->native (on read/enumerate).

## DATA MODEL

- a 32-bit long or a 16-bit word, treated as an ordered byte sequence.
- (the Pascal idiom: a variant record / union overlaying {long} | {two words} | {four bytes} for byte-addressable reversal.)

## INVARIANTS

- the swap is symmetric / involutive: swap(swap(x)) == x -- one routine serves both directions (author and enumerate).
- a LONG reverses all 4 bytes; a WORD reverses 2 -- the field WIDTH selects the form (an APM block-count is a long, a signature is a word).
- the swap is value-only (no side effects) -- it transforms a register/field, it does not touch memory layout.
- on the WRITE path every on-disk field is swapped native->Mac before storage; on the READ path every field is swapped Mac->native after load -- the on-disk format is ALWAYS Mac order, the in-memory value ALWAYS native.
- a signature compare must account for the swap: the source stores/compares $4d50 (the byte-swapped $504d) directly when it skips the runtime swap for a constant.

## EVIDENCE

Utils.pii SwapLong: the `accesseverything` union {l:long | w1,w2:int | b1..b4:byte} and `temp.b4 := aLong.b1 / temp.b3 := aLong.b2 / temp.b2 := aLong.b3 / temp.b1 := aLong.b4` (full reverse); RealSwapInt: `temp.b2 := aint.b1 / temp.b1 := aint.b2` (word swap). Call sites: SetParts `pmMapBlkCount := SwapLong(totPartCount)`, `pmPyPartStart := SwapLong(partStart)`, `pmBootCkSum := SwapLong(DrvrCksum(...))`, `ddSize := RealSwapInt(driverBufLen DIV $200)`; GetParts `realsize.numBlks := swaplong(realsize.numBlks)`. The `pmSig := $4D50 { note backward ordering }` constant-swap.

## PROVENANCE

GS/OS 6.0.1 Advanced Disk Utility Utils.pii (Darryl Lovato 1988; RealSwapInt Monte Benaresh 2/19/91). (C) Apple 1987-92. occ. many (every APM/DDM field) + cross-piece (the SCSI driver xba conversions, the HFS FST big-endian reads). MERGE on signature. MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a macro pair `_SwapLong` (xba each half + swap halves -> 4 bytes reversed) and `_SwapWord` (single xba). Symmetric. Tests: a double-expansion + a behavioral case (swap(swap(x))==x for long + word; a known Mac field reverses to the native value).

---
