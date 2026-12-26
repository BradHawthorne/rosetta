# prim.io.bounded_partial_transfer -- CANONICAL SPEC (structural / asm)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

> prim.io.bounded_partial_transfer -- clamp-and-copy an over-range block transfer (error + partial, with transferCount truth)

## ALGORITHM (language-neutral)
When a requested transfer would run past the end of the device, the well-behaved driver does NOT refuse wholesale -- it clamps the byte count to what fits (BytesToDo := (BlockCount - blockNum) * 512), performs that partial transfer, sets transferCount to the bytes actually moved, AND returns drvr_bad_block so the caller knows it was truncated. Two precondition guards run first: (a) the block size must be the device's ($200) else drvr_bad_count; (b) the request count must be an integral multiple of the block size (req & $1FF == 0) else drvr_bad_count. The range check computes the last block (blockNum + transferBlocks) and compares to BlockCount; on overflow it clamps as above. transferCount always reflects the TRUTH of what moved (so a caller can resume/handle the short transfer).

## DATA MODEL
BlockCount (device size in blocks), blockNum + transferBlocks (the request span), BytesToDo (the clamped byte count), transferCount (the truthful moved count), the errors drvr_bad_block / drvr_bad_count.

## INVARIANTS
- over-range => error AND partial copy of the in-range prefix (the 25-Feb-93 SS fix: previously it errored and copied nothing -- a data-loss-adjacent bug).
- transferCount is always the TRUE number of bytes moved (even on the truncated path) -- the caller can trust it to resume.
- preconditions (block size == device, request count an integral block multiple) are checked BEFORE the range clamp; each has its own distinct error (drvr_bad_count).
- a zero-length request is a clean no-op (return immediately, no error).

## EVIDENCE
Read/Write @CheckSize (BlockSize cmp #OurBlockSize / bne rBadCount), the range check (blockNum+transferBlocks vs BlockCount, bcs ok else DrvrBadBlock + clamp BytesToDo := (BlockCount-blockNum)<<1), @CheckTheCount (requestCount and #$1FF / bne rBadCount). The 25-Feb-93 SS change-log: 'return an error AND copy bytes that are in range'. The zero-length early-out (requestCount ora -> brl Exit).

## PROVENANCE
RAM5 driver -- Matt Deatherage (1990-92), Dave Lyons (DAL), Steve Stephenson (SS), J.C.Mourey (JCM); Apple 1990-93. Owned-redrawn; no Apple code copied. (occ. 1)
