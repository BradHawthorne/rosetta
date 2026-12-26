# prim.loader.macwrite_nibble_decompress — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.loader.macwrite_nibble_decompress`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `loader/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
MacWrite 5.0 compresses paragraph text with a 4-bit dictionary code keyed by a per-file 16-entry byte table (the 'decrypt key', itself loaded from a STR resource). DECODE: read the source one NIBBLE at a time (GetNibble toggles between the high and low nibble of the current source byte, advancing the byte index only after the low nibble). For each nibble value V: (a) V=$0F is the ESCAPE meaning 'a literal byte follows' — read the next two nibbles, shift the first into the high 4 bits and OR the second into the low, producing a raw byte written verbatim; (b) otherwise V is an INDEX into the 16-byte decrypt-key LUT, and LUT[V] is the decompressed character. Each produced byte is stored at resultPtr[Y]; the loop runs until Y reaches the known decompressed size (ScratchSize, read from the paragraph header). The whole inner loop runs in 8-bit accumulator mode (longa off / sep #$20) since it is byte/nibble work. A 'paragraph not compressed' flag ($0800 in the position word) bypasses decode with a straight BlockMove.

## DATA MODEL
Source: the paragraph byte stream (SourcePtr). Decrypt key: MyDecriptKey, 16 bytes copied in from the per-file STR-700 resource. Nibble state: deref+2 = the high/low nibble flag (0=next is high, $FF=next is low), X = source byte index, Y = destination index. ScratchSize = the decompressed length (from the paragraph header). The compression flag is bit $0800 of ThisParaPosition+2.

## INVARIANTS
- GetNibble MUST alternate high-then-low and advance the source byte index ONLY on the low nibble — losing the phase (or advancing on high) desynchronizes the entire stream from that point.
- $0F is the literal-escape sentinel, NOT a dictionary index — treating it as an index reads LUT[15] instead of the following literal, corrupting output.
- The literal byte is (firstNibble<<4)|secondNibble — both nibbles must be consumed; consuming one leaves the stream half-shifted.
- The decode loop terminates on the KNOWN decompressed size (ScratchSize), not on a sentinel — the compressed stream has no in-band end marker, so an wrong size over/under-reads.
- The decrypt-key LUT is per-FILE (loaded from STR 700) — using a wrong/zeroed key decodes to garbage; the key copy-in (16 bytes) must precede the first dictionary lookup.
- The inner loop is 8-bit (longa off) — running it in 16-bit mode reads two source bytes per nibble fetch and mis-indexes.
- An uncompressed paragraph (flag $0800 clear... actually SET=compressed) takes the BlockMove fast path — mis-reading the flag either skips needed decode or wastes a decode on raw text.

## EVIDENCE
MacRez.asm ReadTheText -> decompress: longa Off; GetNibble (bit deref+2 high/low, txy/[sourcePtr],y, toggle flag, inx on low); @UnPackLoop cmp #$000F beq @GetAByte (two-nibble literal) else MyDecriptKey,x lookup -> [resultPtr],y; loop cpy ScratchSize. The 16-byte key copy: @Loop1 lda [theDecryptKey],y / sta myDecriptKey-1,y. The $0800 compression-flag fast path: and #$0800 bne Decompress else BlockMove. Recognized as a UNIQUE decompressor kernel (4-bit dictionary + per-file key LUT) unlike OMF SUPER or RLE/LZ.

## PROVENANCE
GS/OS 6.0.1 Teach MacRez.asm (ReadTheText/decompress/GetNibble) — Apple, Jim Mensch. occ. 1.

## SIGNATURE
decompress: byte-at-a-time (longa off) nibble stream; GetNibble alternates high/low nibble of the source byte (a nibble-flag in deref+2, source index in X); per nibble: $0F = escape -> read TWO more nibbles, combine to a literal byte; else nibble is an index into a 16-byte decrypt-key LUT (MyDecriptKey) -> the decompressed char; write to resultPtr[Y], loop until Y=ScratchSize. The decrypt key comes from a per-file 'STR ' resource (id 700).
