# prim.system.page_protect_bitmap -- CANONICAL SPEC (the ProDOS-8 system memory bit map)

**CANONICAL PRIMITIVE:** `prim.system.page_protect_bitmap`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S distillation of GS/OS 6.0.1 ProDOS-8 (MliSrc.aii, memtabl/vldbuf1). Owned-redrawn.
> ProDOS 8 tracks lower-48K memory as a 1-bit-per-256-byte-page PROTECTION bitmap on the global page
> (`BITMAP` = $BF58, 24 bytes = 192 bits = 48K of pages). A 1 marks a protected page (ProDOS code,
> screen, zero page, stack, the global page); a 0 marks free RAM. Before any file/block buffer is used,
> the kernel SCANS the bitmap across the buffer's page span and rejects the call if any page conflicts.

## ALGORITHM (language-neutral, owned-redrawn)

1. The bitmap is 24 bytes; byte b, bit (7-p&7) corresponds to page (b*8 + p) of the lower 48K. The
   default ($c0,$00...) protects page 0+1 (zero page + stack) and is overlaid with the text screen, the
   ProDOS global page area, and any installed driver/RAMdisk pages.
2. `cmembit` maps a page number to its (byte index, bit mask) pair.
3. VALIDATE A BUFFER (vldbuf1): given the buffer's high page in usrbuf+1 and a span (2 pages for a 512
   block, +1 if not page-aligned to cover the straddle), walk DOWN from the top page: for each page,
   `AND` the bitmap byte with the page mask; non-zero => CONFLICT => reject ($56 badbuf). When the lowest
   page is reached with no conflict, succeed (carry clear).
4. ALLOCATE: a free file buffer is found by scanning for a span of clear pages; SET those bits (mark
   protected) on allocation, CLEAR on free (freebuf), keeping the bitmap the single source of truth.

## INVARIANTS

- A 1 bit = protected (no read, no buffer allocation); ProDOS dis-allows BOTH reading INTO and allocating
  protected pages. channel: errcode-value ($56).
- The bitmap is a PUBLIC contract at $BF58 -- applications set bits to reserve memory and the documented
  remove-/RAM procedure walks it. channel: record-layout. (This is why the byte before it was changed to
  $00 in 2.0.2d3 -- to stop crashes in apps that scan from the '(C)APPLE' string.)
- A non-page-aligned buffer straddles 3 pages for a 512-byte block; the span scan must cover all 3.
  channel: side-effect (the +1 page inx in devmgr).
- Zero page (page 0) + stack (page 1) are always protected ($c0 default high bits).

## EVIDENCE

- memtabl declaration ($c0,$00,...,24 bytes) on the global page; vldbuf1 the AND-scan-down loop; the
  devmgr 2-or-3 page span setup (`inx inx` + `lda dbufpl ; beq ; inx`); the 2.0.2d3 dated note about the
  byte before the protected-memory machinery.

## PROVENANCE

- **Source**: GS/OS 6.0.1 -- `GS.OS/P8/MliSrc.aii` (memtabl/vldbuf1/cmembit/devmgr buffer setup)
- **Mode**: MODE-S source-input
- **Authors**: James R. Huston (JRH) -- original ProDOS memory model; David A. Lyons (DAL) -- the 2.0.2d3 compat hardening
- **occ.**: 1
- **Owned-redrawn**: re-authored; no Apple code copied.
