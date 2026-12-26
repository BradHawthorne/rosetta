# prim.io.windowed_block_store -- CANONICAL SPEC (kernel / asm)

TAGS: {level: kernel, form: asm}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

> prim.io.windowed_block_store -- the handle-array (memory-mapped) block store: window-walk a logical block range across fixed-size memory chunks

## ALGORITHM (language-neutral)
A block device whose media is N fixed-size memory WINDOWS (16K Memory-Manager handles, each = 32 x 512-byte blocks) rather than one contiguous span. To service a transfer of a logical block range: (1) decompose the start block into a WINDOW INDEX (blockNum >> 5, i.e. div by blocks-per-window) and a BYTE OFFSET within that window ((blockNum << 1) & $3F then << 8 = (blockNum mod 32) * 512). (2) GetChunkPointer: index a parallel HANDLE ARRAY by windowIndex * stride (here 20 bytes per handle entry) added to the first-handle address, deref to the window base pointer. (3) Per iteration move chunkSize = min(window-bytes-remaining = $4000 - offset, bytesToDo) via the byte mover; the FIRST window may start mid-window (nonzero offset), all SUBSEQUENT windows start at offset 0. (4) DecBytesToDo: advance the caller buffer pointer by chunkSize, subtract chunkSize from bytesToDo; if zero, done; else offset:=0, windowIndex++, loop. The CONTIGUOUS-media degenerate case (a single window large enough) collapses to one mover call (the ROM3 path: blockNum*$200 added to a single base pointer, one MOVE_INFO).

## DATA MODEL
windowIndex, windowOffset (byte), chunkSize (this-iteration byte count), bytesToDo (remaining), a base pointer per window; a handle ARRAY (stride S, here 20) indexed by windowIndex; the per-window size W (here $4000) and its block capacity (W/512 = 32); the deref (handle -> pointer) per window.

## INVARIANTS
- windowIndex = blockNum >> log2(W/512); windowOffset = (blockNum mod (W/512)) * 512 -- the two are an exact decomposition of blockNum*512 over a W-sized window.
- only the FIRST window of a transfer may start at a nonzero offset; every subsequent window starts at offset 0 (the transfer is window-aligned after the head).
- per-iteration size is the LESSER of {window bytes remaining, total bytes remaining} -- never overruns a window boundary in one mover call.
- the handle array is indexed by windowIndex*stride (stride is the toolset's handle-record width, 20 here), then DEREFERENCED to the live base pointer each iteration (handles may move; never cache the pointer across a mover that could compact).
- the caller buffer pointer is advanced by chunkSize each iteration (the 4-Mar-93 SS fix: a missing increment silently corrupted multi-window transfers).
- the contiguous case (one window) is the SAME algorithm with a single iteration -- the engine subsumes both.

## EVIDENCE
ROM1read/ROM1write (the chunk-walk: lda blockNum / lsr x5 = chunkNum; asl / and #$3F / xba = chunkOffset; @nextChunk: GetChunkPointer / chunkSize := $4000-offset clamped to bytesToDo / ReadAChunk|WriteAChunk / DecBytesToDo / inc chunkNum / loop). GetChunkPointer (chunkNum * 20 + first handle, deref). DecBytesToDo (advance bufferPtr by chunkSize -- the dated SS fix). ROM3read/ROM3write = the contiguous degenerate case. doFormatDevice ROM1Format walks the SAME window array backward to zero it.

## PROVENANCE
RAM5 driver -- Matt Deatherage (1990-92), Dave Lyons (DAL), Steve Stephenson (SS), J.C.Mourey (JCM); Apple 1990-93. Owned-redrawn; no Apple code copied. (occ. 1)
