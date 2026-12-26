# prim.io.block_io_validate -- CANONICAL SPEC (structural / block-device read/write parameter gauntlet)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Validate the parameters of a block-device read or write BEFORE any transfer begins, returning a SPECIFIC error code per failure class so the caller knows exactly what was wrong. The ordered gauntlet:

1. BLOCK SIZE: the requested block size must equal the device's fixed block size (512). Else bad-parameter.
2. INTEGRAL-BLOCK COUNT: the request byte count must be a whole multiple of the block size -- i.e. (count AND (blockSize-1)) == 0 (here count & $1FF == 0). Else bad-count. (This is the 05/20/91 fix -- a non-integral request was previously accepted and corrupted the last partial block.)
3. BLOCK NUMBER IN 16 BITS: the high word of the starting block number must be 0 (the device's block space fits in 16 bits). Else bad-block.
4. START BLOCK IN RANGE: the starting block must be < the device's block count (from the DIB). Else bad-block.

A separate ZERO-COUNT pre-check (before the gauntlet) short-circuits a count of 0 to immediate success without validating anything else (nothing to do).

The gauntlet returns carry-clear + A=0 on success, or carry-set + A=the specific error code on the first failure -- it is a fail-fast cascade, each check loading its own error code into a register before the comparison so the failure branch just commits it.

## DATA MODEL
- inputs: the driver DP {block size, request count (32-bit), block number (32-bit), DIB pointer}.
- the three error codes: bad-parameter (wrong block size), bad-count (non-integral), bad-block (high word set or start >= block count).
- the device block count read from the DIB (the same limit the per-block end-of-card check uses).

## INVARIANTS
- DISTINCT ERROR PER FAILURE CLASS: size != bad-count != bad-block; the caller can distinguish a misconfigured block size from a misaligned count from an off-the-end block. The error code is pre-loaded into X before each compare so the failure path is a single `txa / sec / rts`.
- INTEGRAL-BLOCK IS MANDATORY (THE 05/20/91 INVARIANT): (count & (blockSize-1)) must be 0; a non-integral count is rejected, not truncated. Before this fix a partial trailing block was silently mis-transferred.
- HIGH WORD OF BLOCK NUMBER MUST BE ZERO: the device's address space is 16-bit blocks; a 32-bit block number with a non-zero high word is out of range by construction.
- RANGE IS START-BLOCK ONLY HERE; END IS CHECKED PER BLOCK LATER: the gauntlet only validates the STARTING block < block count; the per-block end-of-card check (prim.io.unrolled_window_burst) catches a run that walks off the end mid-transfer. The two share the DIB block-count limit.
- ZERO COUNT IS SUCCESS, NOT AN ERROR: a request count of 0 returns clc/A=0 before the gauntlet (a legal no-op).
- VALIDATE BEFORE TOUCHING HARDWARE: the whole gauntlet runs before the address latch or data window is touched -- a rejected request never starts a partial transfer.

## EVIDENCE
vrw: `ldx #drvr_bad_parm / lda blk_size / cmp #512 / bne vrw2` ; `ldx #drvr_bad_count / lda req_cnt / and #$1ff / bne vrw2` ; `ldx #drvr_bad_block / lda blk_num+2 / bne vrw2` ; `lda blk_num / cmp [dib],blk_cnt / bcc vrw3 (ok)` ; vrw2 `txa / sec` ; vrw3 `rts`. The read/write zero-count exit: `lda req_cnt / ora req_cnt+2 / bne work / clc / rts`. The 05/20/91 GAB change-log: 'vrw now returns drvr_bad_count error when the request count is a non-integral multiple of the block size.'

## PROVENANCE
GS/OS 6.0.1 Slinky (RAM card) Driver slinky.aii v1.01 (vrw + the read/write zero-count exits) -- MVS (the gauntlet), GAB (the drvr_bad_count integral-block fix, 05/20/91). (c) Apple 1990-1993. occ. 1. Behavior understanding; no Apple code copied. The block-device read/write parameter gauntlet (sibling-shared by every GS/OS block driver).

## IMPL (LAYER 2)

; ===== prim.io.block_io_validate -- block read/write parameter gauntlet =====
; OWNED, RE-AUTHORED. Re-drawing of the Slinky vrw validation.
; Fail-fast cascade; each check pre-loads its OWN error code into X.
; INPUT: driver DP {blk_size, req_cnt, blk_num, dib_ptr}.  OUTPUT: clc/A=0 ok, or
;   sec/A=errcode on the first failure.  &bsize = the fixed block size (512).
        MACRO
&lab    _BlockIoValidate &bsize,&E_parm,&E_count,&E_block
&lab    ldx   #&E_parm                ; wrong block size
        lda   <drvr_blk_size
        cmp   #&bsize
        bne   @bad
        ldx   #&E_count               ; non-integral block count (the 05/20/91 invariant)
        lda   <drvr_req_cnt
        and   #&bsize-1
        bne   @bad
        ldx   #&E_block               ; block number high word set
        lda   <drvr_blk_num+2
        bne   @bad
        lda   <drvr_blk_num           ; start block >= device block count
        ldy   #blk_cnt
        cmp   [<drvr_dib_ptr],y
        bcc   @ok
@bad    txa
        sec                          ; carry = error, A = the specific code
        rts
@ok     rts                          ; carry clear (cmp set it), caller adds A=0
        MEND
; NOTE: the zero-count fast exit (lda req_cnt / ora req_cnt+2 / bne ... / clc / rts)
; precedes this gauntlet at the call site -- a 0 count is a legal no-op, not a failure.
