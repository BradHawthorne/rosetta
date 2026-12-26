# prim.io.transactional_space_precompute — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.transactional_space_precompute`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.transactional_space_precompute - CANONICAL SPEC (two-pass pre-write deploy space verification)

**CANONICAL PRIMITIVE:** prim.io.transactional_space_precompute
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> Owned-redrawn study of the GS/OS 6.0.1 Installer CalculateSpace. Before a multi-file deploy writes ANYTHING, verify the destination volume will hold it - by summing source sizes and netting them against the space freed by the files they replace. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Two passes over the compiled FileSpec stream, run BEFORE any copy:

1. SOURCE PASS (SourceSpaceLoop). For each record that will copy (not a pure delete), Get_File_Info the SOURCE; its size = dataEOF blocks + resourceEOF blocks (BOTH forks). Store that size into the record's SourceSize slot (so the copy pass need not re-stat). Accumulate TotalBlocksForInstall. Track the LargestSize (the biggest single file, for the copy buffer). A pure-delete record (mode bit15 set) contributes size 0. Apply the C/F match gates HERE too (a mismatch aborts the whole deploy before any write).
2. DESTINATION PASS (SpaceLoop). For each record, Get_File_Info the DESTINATION. If it exists and will be replaced/deleted, its blocks are FREED (add to FreeSpace). A VolumeNotFound is retried (insert-disk); a FileNotFound on a delete/boot op is benign. Net the running need against FreeSpace + the volume's free blocks; a shortfall accumulates into NegSpace and sets NegativeFlag.
3. VERDICT. If NegativeFlag is set (sources + new-dirs exceed frees + free space), notify the user ($0088, the blocks-short message) and abort - NO files are touched. Else proceed to the copy pass.

The key property: the space check is COMPLETE and TRANSACTIONAL - the deploy either fits (and proceeds) or fails cleanly (and writes nothing), never half-installs and runs out.

## DATA MODEL

- per-record SourceSize slot (filled by pass 1); TotalBlocksForInstall, LargestSize, FreeSpace, NegSpace, NegativeFlag.
- the destination volume's total/free blocks (Volume call).
- both-fork sizing: dataEOF + resourceEOF (a forked file's true footprint).

## INVARIANTS

- the space check completes BEFORE any destructive op; a shortfall aborts with ZERO files touched (transactional).
- a file's size is BOTH forks (data + resource); a resource-forked file is not under-counted.
- the space freed by a replaced/deleted destination is credited against the need (net, not gross).
- pure-delete records contribute 0 to the install need (and credit their dest's freed blocks).
- the match gates (C/F) are evaluated in the source pass, so a mismatch aborts before the space verdict (fail-fast).
- LargestSize is tracked so the copy buffer can be sized to the biggest single file.

## EVIDENCE

Install.asm CalculateSpace: SourceSpaceLoop's GetInfoEOF + GetInfoResEOF sum into TotalFileSize/LargestSize + the store into the SourceSize slot; the Flag3 (delete) => size 0 branch; the CheckFlagWord/NextFlag C/F gates inside the source pass; SpaceLoop's dest Get_File_Info + the FreeSpace credit on delete + the NegSpace/NegativeFlag shortfall accumulation; the $0088 (Err88Blocks) short-on-space abort.

## PROVENANCE

GS/OS 6.0.1 Installer CalculateSpace - Ron Lichty. (C) Apple 1987-1993. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) - ON DEMAND

spec-only: the two-pass net-space transaction is frozen. A deploy planner instantiates {sum-sources-both-forks, credit-replaced-dests, abort-on-shortfall-before-any-write}.
