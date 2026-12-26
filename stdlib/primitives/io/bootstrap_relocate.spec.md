# prim.io.bootstrap_relocate — CANONICAL SPEC (the externally-sized overlap-safe backwards-page block relocator)

**CANONICAL PRIMITIVE:** prim.io.bootstrap_relocate
**TAGS:** {level: kernel, form: asm}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 net-boot relocators (IIeBlocks/reloc.aii; the Dispatcher/Quit monitor-MOVE to $D100). Owned-redrawn. The kernel that moves a just-loaded code blob to its run address when source and destination OVERLAP, sized at build time by external symbols. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A bootstrap loads several blobs contiguously at one address, then must relocate them to their separate RUN addresses, which may OVERLAP the load region. To avoid clobbering not-yet-moved bytes, the move runs HIGH-TO-LOW (backwards):

1. compute total = sum of the blob sizes (from EXTERNAL build symbols, e.g. P8Size + LogonSize — defined by the build via -d, so the same relocator serves any size set).
2. split total into FullPages (whole 256-byte pages) + a LastPage remainder.
3. point src/dest at the LAST (highest, partial) page: dest = runBase + FullPages, src = loadBase + FullPages.
4. move the partial last page byte-by-byte descending (Y from LastPage-1 to 0), then fall into the whole-page loop: decrement src+1/dest+1 (previous page), move a full 256 bytes descending, repeat for FullPages/256 pages.
5. jmp the run entry.

The descending order guarantees overlap-safety when dest > src (the common case — relocating UP); for the monitor-MOVE variant (Dispatcher/Quit), the Apple // MOVE routine ($FE2C) with A1(src-start)/A2(src-end)/A4(dest) does the equivalent ascending move where the LC-resident destination ($D100) does not overlap the source.

## DATA MODEL

- src/dest: 2-byte zero-page pointers (page-granular in the backwards loop).
- the size symbols: external build-time constants -> FullPages, LastPage.
- the run + load base addresses: fixed (the staged_bootstrap_chain's per-stage addresses).

## INVARIANTS

- the move is BACKWARDS (high page to low, high byte to low within a page) so a dest-above-src overlap never clobbers an unmoved source byte.
- the size is EXTERNALLY parameterized (build symbols), so the relocator is reused for different stage layouts without edit.
- the partial last page is moved first, then the whole pages, as a single descending sweep (the LastPage count primes the loop, then it falls into the FullPages loop — one code path).
- the relocator is page-granular in the bulk loop (Y counts within a page; src+1/dest+1 step pages) — a standard 6502 large-block move shape.
- the monitor-MOVE variant relies on the destination ($D100 LC) NOT overlapping the source.

## EVIDENCE

reloc.aii: TotalSize=P8Size+LogonSize (external -d symbols); LastPage = TotalSize mod 256; FullPages = TotalSize - LastPage; the dest/src primed at +FullPages; the loop's 'ldy #LastPage / ldx #FullPages div 256' priming then the descending 'dey / cpy #$FF / dec src+1 / dec dest+1 / dex / cpx #$FF'; final 'jmp LogonStart'. Dispatcher.aii/Quit.aii: the A1/A2/A4 setup + 'jsr MOVE' ($FE2C) relocating the 3-page quit code to $D100 (the 'must remain no larger than 3 pages' size constraint).

## PROVENANCE
Mark Day (MSD), Richard B. Hoiberg (RBH), Greg Seitz, David A. Lyons (DAL), David Su (DES); Apple 1983-1993. Owned-redrawn; DES against public FIPS-46; no Apple bytes copied. occ. 1.
