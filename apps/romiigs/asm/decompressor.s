;-----------------------------------------------------------------------------
; decompressor.s - Packed-ROM tier-2 blob decompressor (RLE + LZ4), 65816
;
; Assembled to raw bytes by romiigs RomPacker (BuildRunner, format="binary"),
; asserted <= DECOMPRESSOR_SIZE (512) and 0xEA-padded into the ROM image right
; after the dispatcher.
;
; Implements BOTH stream formats produced by core/compression.py, selected by
; the per-entry compression-algo byte the blob directory now carries:
;     ALGO_NONE(0) nothing to do   ALGO_RLE(1)   ALGO_LZ4(2)
;
; FORMATS (must match compression.py byte-for-byte):
;  RLE  (RLECompressor):
;     ctrl < $80 : literal run of (ctrl+1) bytes follow
;     ctrl >=$80 : repeat the next single byte (ctrl-$80+3) times
;  LZ4  (LZ4Compressor, MIN_MATCH=4):
;     token = (match_len<<4) | lit_len
;     if lit_len  == $0F: add $FF extension bytes until one < $FF, then add it
;     copy lit_len literal bytes
;     if the source is now exhausted this was the final literal run -> stop
;     offset = next two bytes, little-endian (distance back into output)
;     match_len = (token>>4) + 4; if (token>>4)==$0F: same $FF-extension scheme
;     copy match_len bytes from (dst-offset), allowing overlap
;
; ABI (matches the dispatcher's LoadTool call site):
;   entry 16-bit native; SRC/DST/SRCEND/ALGO pre-loaded in direct page by the
;   loader; X = source offset, Y = dest offset on entry (also mirrored to
;   SRC/DST).  Source & dest are addressed absolute,X / absolute,Y within the
;   bank the loader set in DBR before the JSL here.  Index registers stay 8-bit
;   for byte moves except where 16-bit counts are computed.  Returns via RTL.
;
; Approach: a single 8-bit "emit one byte to DST" primitive (EmitByte) keeps the
; byte in A and advances DST; counts live in the 16-bit TMP word.  This avoids
; any mid-loop mode juggling of the data byte.
;
; NOTE: full functional validation needs execution (the gssquared boot-gate,
; currently DEFERRED).  Structural gate proves: assembles clean, size<=512.
;-----------------------------------------------------------------------------

        MACHINE 65816
        LONGA   ON
        LONGI   ON

; Direct-page scratch (loader-assigned; defaults keep it self-contained) -------
        AIF     DEF(DP_BASE),have_dp
DP_BASE         equ $20
have_dp ANOP
SRC             equ DP_BASE+0       ; word: current source offset
DST             equ DP_BASE+2       ; word: current dest offset
SRCEND          equ DP_BASE+4       ; word: source end (= SRC start + comp length)
ALGO            equ DP_BASE+6       ; byte: algorithm selector
COUNT           equ DP_BASE+8       ; word: current run / match length
OFFS            equ DP_BASE+10      ; word: LZ4 back-reference distance
MPTR            equ DP_BASE+12      ; word: LZ4 match read pointer

ALGO_NONE       equ 0
ALGO_RLE        equ 1
ALGO_LZ4        equ 2

        PROC    Decompressor

; --- DECOMPRESS_TOOL entry ---------------------------------------------------
Start   ENTRY
Decompress ENTRY
        rep  #$30                   ; 16-bit A/X/Y
        longa  on
        longi  on
        sep  #$20                   ; 8-bit A to read the algo selector
        longa  off
        lda  ALGO
        cmp  #ALGO_RLE
        beq  DoRLE
        cmp  #ALGO_LZ4
        beq  DoLZ4
        rtl                         ; ALGO_NONE: handled by caller (copy)

DoRLE   brl  RleLoop
DoLZ4   brl  Lz4Loop

;-----------------------------------------------------------------------------
; ReadSrc : A.b <- [SRC]; SRC++  (8-bit A, X preserved via DP indexing)
;-----------------------------------------------------------------------------
ReadSrc ENTRY
        rep  #$30
        longa  on
        longi  on
        ldx  SRC
        sep  #$20
        longa  off
        lda  $0000,x
        rep  #$20
        longa  on
        inx
        stx  SRC
        sep  #$20
        longa  off
        rts

;-----------------------------------------------------------------------------
; EmitByte : [DST] <- A.b; DST++  (enter with 8-bit A holding the byte)
;-----------------------------------------------------------------------------
EmitByte ENTRY
        rep  #$10                   ; 16-bit X/Y (A stays 8-bit)
        longi  on
        ldy  DST
        sta  $0000,y
        iny
        sty  DST
        rts

;=============================================================================
; RLE
;=============================================================================
RleLoop ANOP
        rep  #$30
        longa  on
        longi  on
        lda  SRC
        cmp  SRCEND
        bcc  RleGo
        brl  AllDone
RleGo   jsr  ReadSrc                ; A.b = ctrl
        bmi  RleRep                 ; ctrl >= $80 -> repeat run
; literal run of (ctrl+1) bytes
        rep  #$20
        longa  on
        and  #$00FF
        inc  a
        sta  COUNT
RleLit  jsr  ReadSrc
        jsr  EmitByte
        rep  #$30
        longa  on
        longi  on
        dec  COUNT
        bne  RleLit
        brl  RleLoop
; repeat next byte (ctrl-$80+3) times
RleRep  rep  #$20
        longa  on
        and  #$00FF
        sec
        sbc  #$80
        clc
        adc  #3
        sta  COUNT
        jsr  ReadSrc                ; A.b = byte to repeat
        sta  OFFS                   ; stash the repeat byte (low) in OFFS
RleRep2 lda  OFFS
        jsr  EmitByte
        rep  #$30
        longa  on
        longi  on
        dec  COUNT
        bne  RleRep2
        brl  RleLoop

;=============================================================================
; LZ4
;=============================================================================
Lz4Loop ANOP
        rep  #$30
        longa  on
        longi  on
        lda  SRC
        cmp  SRCEND
        bcc  Lz4Go
        brl  AllDone
Lz4Go   jsr  ReadSrc                ; A.b = token
        rep  #$20
        longa  on
        and  #$00FF
        sta  COUNT                  ; stash full token in COUNT temporarily
; --- literal length = token & $0F (+ $FF extension) ---
        and  #$000F
        sta  OFFS                   ; OFFS = base literal length
        cmp  #$000F
        bne  Lz4Lit
        jsr  Lz4Extend              ; OFFS += extension
Lz4Lit  rep  #$30
        longa  on
        longi  on
        lda  OFFS
        beq  Lz4AfterLit            ; zero-length literal run
        sta  COUNT
Lz4Lit2 jsr  ReadSrc
        jsr  EmitByte
        rep  #$30
        longa  on
        longi  on
        dec  COUNT
        bne  Lz4Lit2
Lz4AfterLit ANOP
; --- if source exhausted, that final literal run ends the stream ---
        rep  #$30
        longa  on
        longi  on
        lda  SRC
        cmp  SRCEND
        bcc  Lz4Match
        brl  AllDone
; --- 16-bit little-endian back-reference offset ---
Lz4Match jsr ReadSrc                ; offset low
        rep  #$20
        longa  on
        and  #$00FF
        sta  OFFS
        jsr  ReadSrc                ; offset high
        rep  #$20
        longa  on
        and  #$00FF
        xba                         ; <<8
        ora  OFFS
        sta  OFFS
; --- match length = (token>>4)+4 (+ $FF extension) ---
        rep  #$20
        longa  on
        lda  COUNT                  ; token still here
        lsr  a
        lsr  a
        lsr  a
        lsr  a
        and  #$000F
        clc
        adc  #4
        sta  COUNT                  ; match length base
        ; was the high nibble $0F ? recompute from token kept? use marker:
        ; recover: high nibble == $0F iff (length-4) == $0F i.e. COUNT-4==$0F
        lda  COUNT
        sec
        sbc  #4
        cmp  #$000F
        bne  Lz4Copy
        jsr  Lz4ExtendMatch         ; COUNT += extension
Lz4Copy rep  #$30
        longa  on
        longi  on
; MPTR = DST - OFFS
        lda  DST
        sec
        sbc  OFFS
        sta  MPTR
Lz4Copy2 rep #$30
        longa on
        longi on
        ldx  MPTR
        sep  #$20
        longa  off
        lda  $0000,x
        jsr  EmitByte
        rep  #$30
        longa  on
        longi  on
        inc  MPTR
        dec  COUNT
        bne  Lz4Copy2
        brl  Lz4Loop

;-----------------------------------------------------------------------------
; Lz4Extend : OFFS += sum of $FF run + first non-$FF byte (literal-length ext)
;-----------------------------------------------------------------------------
Lz4Extend ENTRY
        rep  #$30
        longa  on
        longi  on
Lz4Ext1 jsr  ReadSrc
        rep  #$20
        longa  on
        and  #$00FF
        pha
        rep  #$20
        longa  on
        lda  OFFS
        clc
        adc  1,s
        sta  OFFS
        pla
        cmp  #$00FF
        beq  Lz4Ext1
        sep  #$20
        longa  off
        rts

;-----------------------------------------------------------------------------
; Lz4ExtendMatch : COUNT += sum of $FF run + first non-$FF byte (match-len ext)
;-----------------------------------------------------------------------------
Lz4ExtendMatch ENTRY
        rep  #$30
        longa  on
        longi  on
Lz4Ext2 jsr  ReadSrc
        rep  #$20
        longa  on
        and  #$00FF
        pha
        rep  #$20
        longa  on
        lda  COUNT
        clc
        adc  1,s
        sta  COUNT
        pla
        cmp  #$00FF
        beq  Lz4Ext2
        sep  #$20
        longa  off
        rts

;=============================================================================
AllDone ANOP
        rep  #$30
        longa  on
        longi  on
        ldx  SRC
        ldy  DST
        rtl

        ENDP
        END
