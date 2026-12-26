# prim.io.cluster_chain_fat — CANONICAL SPEC (the FAT allocation cluster-chain walk)

**CANONICAL PRIMITIVE:** `prim.io.cluster_chain_fat`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 MS-DOS FST FAT layer (Greg Branche). Owned-redrawn.
> The defining idiom of a FAT file system: a file's data blocks are NOT contiguous and NOT indexed by a
> per-file index block — they are a singly-linked LIST threaded through one shared global table (the File
> Allocation Table), each cluster's table slot naming the NEXT cluster. The FST-guts analog of the
> ProDOS index-block / HFS-extent locate-the-Nth-block service. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The File Allocation Table (FAT) is one array, resident in the VCR, indexed by cluster number; slot[c] holds
the SUCCESSOR cluster of c (or an end-of-chain sentinel). Three operations compose the whole layer:

**(1) GET-NEXT (`get_fat_entry`): cluster -> successor.** The table is one of two widths, recorded per-volume
(FAT_type: 0 = 12-bit clusters, !=0 = 16-bit). 16-bit is a plain word index (`cluster*2`, load word). 12-bit
is the distinctive case: entries are packed 1.5 bytes each, so the byte offset is `cluster + (cluster>>1)`
(i.e. cluster * 1.5), the word at that offset is loaded, and an ODD cluster shifts the loaded word right 4
bits (`>>4`) while an EVEN cluster masks `AND $0FFF` — because two 12-bit entries share three bytes
(even = low 12 bits of the pair, odd = high 12 bits). The successor is compared against the end-of-chain band
(`>= $0FF0` for 12-bit, `>= $FFF0` for 16-bit) and the carry is RETURNED SET at end-of-chain — so the caller
loops `bcc` to walk and falls through on the last cluster. (Free = slot value 0; cluster 0/1 are reserved.)

**(2) CLUSTER-TO-BLOCK (`Cluster2Block`): cluster -> absolute device block.** Cluster 0 is the special
ROOT-DIRECTORY pseudo-cluster (its block = `root_dir_block` from the VCR). A real cluster's first data
cluster is #2, so `block = data_start + (cluster-2) * sectors_per_cluster`. The multiply is done by the
SHIFT-AND-ADD idiom (`prim.math.mul_shiftadd`): sectors_per_cluster is always a power of two on FAT, so the
routine shifts the cluster left once per set bit of sectors_per_cluster (LSR the multiplier, ASL the
multiplicand) — a multiply specialized to a power-of-two multiplier.

**(3) CHAIN-LENGTH (`count_blks_used`): first-cluster -> blocks.** Walk the chain from the first cluster
counting clusters until end-of-chain (the `bcc loop` on get_fat_entry's carry), then multiply the cluster
count by sectors_per_cluster (here via the IntMath `Multiply` $090B toolcall — the general case, since the
count is not a constant). The root directory (first-cluster 0) is the exception: its length is
`data_start - root_dir_block` (the fixed-size root area between the FATs and the data area), not a chain.

Locating the Nth block of a file is therefore: start at the file's first cluster, GET-NEXT (N / spc) times,
then CLUSTER-TO-BLOCK + (N mod spc). The directory IS a file (a chain of clusters, except the fixed root),
so `find_file` walks the same chain to read successive directory clusters.

## DATA MODEL

- FAT: a word/12-bit-packed array in the VCR (`vcr.FAT_start`, copied from disk at mount, `FAT_byte_count` long);
  `fat_ptr` = a DP long into it.
- VCR FAT fields: `FAT_type` (0=12bit/!=0=16bit), `cluster_size` (sectors-per-cluster, a byte), `data_start`
  (first data block), `root_dir_block`, `total_sectors`, `FAT_size`, `FAT_count`.
- sentinels: end-of-chain >= $0FF0 (12-bit) / $FFF0 (16-bit); free = 0; reserved = clusters 0 and 1.

## INVARIANTS

- the 12-bit packing is cluster*1.5 byte offset + even-mask($0FFF)/odd-shift(>>4); getting this wrong reads a
  neighbour's entry (the load-bearing FAT12 subtlety).
- the first DATA cluster is #2 (clusters 0,1 reserved), so the block math subtracts 2 before scaling.
- cluster 0 means the ROOT directory (a fixed-size, NON-chained region) — every chain walk must special-case it.
- end-of-chain is a BAND (>=$FF0/$FFF0), not a single value, and is surfaced as carry-set so the walk is `bcc`.
- sectors-per-cluster is a power of two (FAT invariant) -> Cluster2Block can use shift-add, but count_blks_used
  uses a general multiply because the cluster count is data-dependent.

## EVIDENCE

The MS-DOS FST `get_fat_entry`: the FAT_type branch; the 12-bit `lsr a / adc 2,s` (=*1.5) index with the
`bcc @even` odd/even shift-vs-mask; the `cmp #$0FF0`/`cmp #$FFF0` carry-returning end test. `Cluster2Block`:
the `bne @real_cluster` root special-case, `dec a dec a` (-2), the `@loop lsr/asl` power-of-two multiply,
`adc data_start`. `count_blks_used`: the `@loop jsr get_fat_entry / bcc loop` chain count then the `$090B`
IntMath Multiply by cluster_size, with the root `data_start - root_dir_block` exception. `find_file`'s
`@next_cluster` re-walks the same get_fat_entry/cluster2block to advance through directory clusters.

## PROVENANCE

GS/OS 6.0.1 MS-DOS FST (`get_fat_entry`/`Cluster2Block`/`count_blks_used`) — Greg Branche
(GAB), based on Rob Turner's ProDOS FST. (C) Apple 1987-1992. occ. 1. No Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a C/asm allocation-map walker parameterized by {entry-width (12/16-bit), eoc-band, reserved-count,
root-special-case, spc}. A modern FAT support layer (USB-stick / SD-card / DOS-image mount) IS a new instance of
this walker; the spec is the contract a modern FAT32 extension must honor (32-bit entries = a new width param).
