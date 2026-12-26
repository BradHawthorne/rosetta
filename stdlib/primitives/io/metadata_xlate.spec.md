# prim.io.metadata_xlate — CANONICAL SPEC (foreign-FS → GS/OS metadata translation)

**CANONICAL PRIMITIVE:** `prim.io.metadata_xlate`
**TAGS:** `{level: structural, form: spec-only}`  (FST metadata mapping; impl on demand)
**DOMAIN:** `io/`

> **MODE-S source-input distillation** of the AppleShare FST `get_file_info`/`create` metadata handling
> (GS/OS 6.0.1). The value is the *translation discipline*: an FST's defining job is to present a FOREIGN
> file system's metadata in GS/OS (ProDOS) terms and back. Re-authored, never byte-copied.

---

## ALGORITHM (language-neutral)

An FST is a **bidirectional semantic adapter**. On the way OUT (read), it maps the foreign server's
attributes into the ProDOS/GS-OS shape every GS/OS app expects; on the way IN (write/create), it maps
GS/OS-supplied attributes into the foreign format. Three translations recur:

**(1) Filetype / auxtype reconciliation.** GS/OS files carry a ProDOS *filetype* (a byte) + *auxtype* (a
word). A foreign server may not store these natively; the FST:
- sanitizes returned values (clear a bogus high byte of the filetype and high word of the auxtype that some
  servers fill with garbage; treat a sentinel like `$FFFFFFFF` auxtype as zero) so downstream code (e.g. a
  file-copy) does not choke;
- when the native ProDOS type/auxtype are BOTH zero, derives them from a foreign type tag (a small mapping
  table from the foreign type to an Apple II filetype) so the file is usable on the GS;
- forces consistency for special storage types (a directory ⇒ filetype = directory, auxtype = 0).

**(2) Access-rights conversion.** ProDOS encodes access in a single attribute byte (read / write / rename
/ destroy / backup bits). The foreign protocol (AFP) encodes permissions as owner/group/world right sets.
The FST converts each direction: a GS/OS access word ⇒ the foreign privilege fields on create/set, and the
foreign privileges ⇒ a ProDOS access byte on get (with the FST's policy folding the multi-principal rights
into the single-user byte the GS expects).

**(3) Date/time conversion.** ProDOS and the foreign protocol use different epoch/encodings. The FST
converts ProDOS date/time ⇄ the foreign timestamp, honoring a "no date supplied" convention (a zero
ProDOS date means *don't set it* — crucially NOT the same as "the foreign zero/epoch date", a subtlety the
original calls out once the foreign format gained post-year-2000 dates and zero stopped being a safe
"unset" sentinel).

## DATA MODEL

- **ProDOS side:** filetype (byte), auxtype (word), access (byte: bits for destroy/rename/backup/write/read),
  date+time (ProDOS-packed words).
- **Foreign side:** a type tag, owner/group/world privilege sets, a protocol timestamp.
- **mapping table:** foreign-type → Apple II filetype (consulted only when the native type is absent/zero).
- **sentinels:** garbage high byte/word to clear; `$FFFFFFFF` auxtype → 0; zero ProDOS date = "unset".

## INVARIANTS

- **Never present un-GS-usable metadata** — sanitize bogus high bytes/words and sentinels so GS/OS apps
  (notably file-copy / the Finder) get clean values.
- **Derive only when native is absent** — the foreign-type → Apple-type mapping fires only when the ProDOS
  type AND auxtype are both zero, so a server that DOES store native types is respected.
- **Directory forces its type** — a directory storage type pins filetype = directory, auxtype = 0,
  regardless of what was supplied.
- **"Unset" ≠ "epoch"** — a zero ProDOS date means *leave it*, distinct from the foreign zero date; the
  FST must not conflate them (the post-2000 correctness fix).
- **Round-trip safety** — set-then-get should not corrupt metadata the FST claims to preserve.

## EVIDENCE

Distilled from `get_file_info` (the change-log + code: clear filetype high byte and auxtype high word;
`$FFFFFFFF` auxtype → 0; HFS-type → Apple II-type conversion only when type/auxtype are both zero) and
`create` (storage-type-$0F ⇒ directory pins filetype $0F/auxtype 0; `convert_access` for the ProDOS access
word ⇄ AFP privileges; `time_pro_afp` for ProDOS→AFP date, with the 30-Jan-92 note that zero can no longer
double as "no date given" once post-2000 dates are supported). Correctness argued from the
derive-only-when-absent + unset-≠-epoch invariants.

## PROVENANCE

GS/OS 6.0.1 AppleShare FST `get_file_info` / `create` (`convert_access`, `time_pro_afp`) — **Mark Day
(MSD)**. occ. 2 (read path + create/write path). MODE-S source-input distillation; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

- **`c` (cciigs):** a `xlate_get(foreign_meta) -> prodos_meta` / `xlate_set(prodos_meta) -> foreign_meta`
  pair with the type table + access/date converters — the natural back-end home, authored from this SPEC;
  reused by every FST (HFS, ProDOS, MS-DOS) so the mapping table is the only per-FS variation.
- **`asm` (asmiigs):** the date pack/unpack and access-bit fold are small enough to inline as kernels if a
  hot path needs them.

---
