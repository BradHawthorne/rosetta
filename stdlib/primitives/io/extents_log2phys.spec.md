# prim.io.extents_log2phys — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.extents_log2phys`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Translate a file-relative allocation-block number (FABN) into a volume physical block, for a file whose data is stored as a list of EXTENTS (contiguous runs). Each fork keeps its FIRST three extents inline in its catalog record / FCR as an Extents Record = 3 * {start allocation block (W), number of allocation blocks (W)}. To map FABN: accumulate the running file-block base across the inline extents; if FABN < runningBase + ext.numABN, the target is in this extent and physABN = ext.startABN + (FABN - runningBase). If FABN is beyond all three inline extents, the file has overflowed into the Extents Tree (ETree): search it (et_search_rec) with the key {forkType($00 data/$ff rsrc), fileID, the FABN-band the record starts at} to fetch the next 3-extent record, and continue the running-base walk. Once physABN is known, the physical disk block = vcr_ablk_start + physABN * (pblks_per_ablk) + (intra-allocation-block physical-block offset). The ETree is itself a B-tree (prim.fs.btree_engine) keyed differently from the catalog — the SAME engine, a different comparator (et_compare_key).

## DATA MODEL
Extent Descriptor = {ext_start_ablk(W), ext_num_ablks(W)} (len 4); Extents Record = 3 descriptors (len 12, num_ext_desc=3). Inline: fcr_ext (12B) in the file/tree FCR; on disk fil_data_ext/fil_rsrc_ext in the catalog file record. ETree key (eky): {key_len(B), fork_type(B), file_id(L), ablk_num(W)}; ETree record = an Extents Record. allocation-block-to-physical: vcr_ablk_start (first ablk's physical block), vcr_ablk_size, pblks_per_ablk = ablk_size/512.

## INVARIANTS
- The inline 3 extents are searched BEFORE the ETree — the common case (an unfragmented file fits in <=3 extents) never touches the tree; correctness requires the running-base accumulation match the on-disk extent order.
- ETree extent records are keyed by the STARTING FABN of the record; a search for FABN must find the record whose band CONTAINS it (lower_bound on the band), i.e. the largest key <= FABN within {forkType,fileID}.
- fork_type ($00 data / $ff resource) is part of the ETree key — data and resource forks of one file share the fileID but never collide.
- physABN -> physical block uses vcr_ablk_start + physABN*pblks_per_ablk; an off-by-one in ablk_start (HFS counts allocation blocks from the first ALLOCATABLE block, not block 0) mis-reads every block.
- A FABN past physical EOF (fcr_peof) is a logic error (caller must bound to EOF); the mapper assumes the FABN is allocated.

## EVIDENCE
et_log_2_phys (hfs.fst.btree ~5012) + et_search_rec (~6157) + et_get_rec/et_compare_key; the inline-then-tree structure is implied by fcr_ext (12B, 3 extents) in equ + the ETree key model (eky_fork_type/eky_file_id/eky_ablk_num) + num_ext_desc=3. calc_next_block (main ~11225) computes the per-block advance using block_count (blocks-until-end-of-extent). The {forkType,fileID,startABN} ETree key and the 3-inline-extents model are the standard HFS extent map.

## PROVENANCE
GS/OS 6.0.1 HFS FST et_log_2_phys/et_search_rec/calc_next_block (Cary Farrier; Cheryl Ewy) (occ. 1)

## SIGNATURE
et_log_2_phys(FABN=file alloc block #): walk the 3 inline extent descriptors {startABN, numABN} in the FCR (fcr_ext); if FABN falls within an extent, physABN = ext.start + (FABN - runningBase); if past all 3, search the Extents Tree (et_search_rec keyed by {forkType, fileID, FABN-band}) for the overflow extent record; physical block = ablk_start + physABN*pblks_per_ablk + intra-ablk offset
