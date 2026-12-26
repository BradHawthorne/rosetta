# prim.io.alloc_bitmap_firstfit — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.alloc_bitmap_firstfit`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
First-fit allocation over a volume allocation bitmap (1 bit per allocation block, bit set = allocated, stored MSB-first within each 16-bit word so bit15 is the lowest-numbered block). To allocate N blocks (N = ceil(requestBytes / ablk_size), computed once by an unsigned divide-rounding-up): start the scan at the volume's rolling allocation pointer (vcr_alloc_start) — a next-fit optimization so successive allocations don't re-scan from 0. Walk the bitmap word by word; a word of all-ones ($ffff) is fully allocated so skip 16 blocks at once; otherwise test bit15 (the current block): if free, and a CONTIGUOUS allocation was requested, count consecutive free bits — if the run reaches N it's big_enough; if it hits an allocated bit before N it's too_small, advance past the run and retry. On reaching end-of-volume, set a wrap flag and restart the scan at block 0; if EOV is hit a SECOND time (wrap already set, or scan returns to the original start) the volume is full. A successful grant is rounded UP to the file's clump size (vcr_fclump_size / fcr_clump_size) to reduce fragmentation — EXCEPT when allocating nodes for a B-tree (a deliberate exception, CAE 4/4/91: don't over-allocate tree growth). The bitmap is then marked (update_bitmap) and vcr_free_ablks decremented. dealloc_blocks is the inverse (clear the run's bits, bump free count).

## DATA MODEL
Bitmap: vcr_vbm_start = first physical block of the bitmap; 1 bit/ablk, MSB-first per word. VCR fields: vcr_num_ablks (total), vcr_free_ablks (free count, the fast empty/full gate), vcr_alloc_start (rolling next-fit cursor), vcr_ablk_size, vcr_fclump_size. Working regs: d2=current starting block, d3=flags (bit15=wrapped-EOV, bit7=used-vcr-alloc-start, alloc_contig bit), d7=fragment length, a1=num_ablks, a2=blocks requested, a4=blocks-until-EOV. get_bitmap_bit/get_next_bit/get_next_word are the bitmap-word cursor (cache the relevant bitmap block, advance bit/word).

## INVARIANTS
- vcr_free_ablks is the authoritative free count and the FAST PATH: alloc returns vol_full immediately if it's 0; it MUST be kept exactly in sync with the bitmap or the allocator livelocks or double-allocates.
- Bits are MSB-first within a word (bit15 = lowest block); the scan tests bit15 (bpl = free) and shifts — a wrong bit order corrupts the whole map.
- The wrap flag (d3 bit15) makes the scan visit every block AT MOST twice; without it a fragmented volume could loop forever — the second EOV with wrap set is the definitive vol_full.
- Contiguous requests require an UNBROKEN run of N free bits; a fragment shorter than N is abandoned (advance past it) — the allocator never returns a short contiguous run.
- The clump round-up is SKIPPED for tree-node allocation (the documented exception) — applying it to trees wastes space on every node grow.
- long_divide_up (round-up divide) computes blocks-needed; a round-DOWN would under-allocate the last partial block.

## EVIDENCE
alloc_blocks verbatim (hfs.fst.btree ~14058): the vcr_free_ablks==0 fast vol_full, long_divide_up for ablks-requested, vcr_alloc_start start (d3 bit7), the get_bitmap_bit/check_ones (all-ones skip-16) loop, `bit15 clear -> found_free`, the check_fragment contiguous counter (d7 vs a2-requested vs a4-till-EOV), at_eov wrap (d3 ora #$8000; stz d2), and `doit` with the `ldy #fcr_type` clump round-up + the explicit '@@@ 4/4/91 CAE don't round trees' comment. get_bitmap_bit/get_next_bit/get_next_word + update_bitmap + dealloc_blocks complete the cursor + writeback + inverse. MSB-first proven by `lda d0; bpl found_free` (bit15 test) and `cmp #$ffff` all-ones.

## PROVENANCE
GS/OS 6.0.1 HFS FST alloc_blocks/dealloc_blocks/get_bitmap_bit/get_next_bit/get_next_word/update_bitmap (Cary Farrier, Cheryl Ewy) (occ. 1)

## SIGNATURE
alloc_blocks: requestBytes/ablk_size = ablks needed (long_divide_up); start at vcr_alloc_start (or caller's start); loop get_bitmap_bit -> word; all-ones? skip 16; bit15 clear = free; for contiguous, count consecutive free bits until == request (big_enough) or hit allocated (too_small, advance + retry); at EOV set a wrap bit and restart at block 0; second EOV = vol_full; round grant up to clump size (except trees)
