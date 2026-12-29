; rt_core2.s - the shared runtime, part 2 of 2 (the C library: malloc/free/exit,
;   str* and mem*; the Pascal string library; random numbers; Pascal file I/O;
;   the static result buffers).
;
; Assembled by both rt.s and rt_fixed.s after their float layer; see rt_core1.s.

;=======================================================================
; C STANDARD LIBRARY: MEMORY ALLOCATION
;
; These follow the C calling convention:
;   - Args pushed right-to-left by caller
;   - Caller cleans up args after return
;   - RTL to return (no stack adjustment)
;=======================================================================

;=======================================================================
; MALLOC  ~malloc
; Args: size(2)    [stack: ret(3) size(2)]
; Returns: pointer in A(lo) / X(hi), or A=0 X=0 on failure
; ABI => A   args 2 · SP +0 · CALLER removes the 2 argument bytes
;            result: A = pointer low word, X = bank; A=0 X=0 on failure
;=======================================================================
~malloc START
        PEA $0000           ; result space (high)
        PEA $0000           ; result space (low)
        PEA $0000           ; size high (always 0 for 16-bit)
        LDA 10,S            ; size (was 4,S; +6 from 3 PEAs)
        PHA                 ; size low
        PEA $0000           ; ownerID = 0 (current app)
        PEA $C005           ; attributes: locked, fixed, noSpecialMem
        PEA $0000           ; location high
        PEA $0000           ; location low
        LDX #$0902          ; NewHandle
        JSL $E10000
        BCS _fail
        PHD
        TSC
        TCD                 ; <3..6 = handle on stack
        LDA [<3]            ; ptr_lo
        PHA
        SEP #$20
        LDY #2
        LDA [<3],Y          ; ptr_bank
        REP #$20
        AND #$00FF
        TAX                 ; X = ptr_bank
        PLA                 ; A = ptr_lo
        PLD
        PLY                 ; drop handle_lo
        PLY                 ; drop handle_hi
        RTL
_fail   PLA
        PLA
        LDA #0
        TAX
        RTL
        ENDP
;=======================================================================
; MALLOC32 - C size_t-width entry point; legacy ~malloc stays 16-bit.
; Pass the full size to the Memory Manager, including its high word.
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: A = pointer low word, X = bank; A=0 X=0 on failure
;=======================================================================
~malloc32 START
        PEA $0000           ; result space (high)
        PEA $0000           ; result space (low)
        LDA 10,S            ; size_hi (was 6,S; +4 from 2 PEAs)
        PHA
        LDA 10,S            ; size_lo (was 4,S; +6 from 2 PEAs + PHA)
        PHA
        PEA $0000           ; ownerID = 0
        PEA $C005           ; attributes
        PEA $0000           ; location high
        PEA $0000           ; location low
        LDX #$0902          ; NewHandle
        JSL $E10000
        BCS _fail
        PHD
        TSC
        TCD                 ; <3..6 = handle on stack
        LDA [<3]            ; ptr_lo
        PHA
        SEP #$20
        LDY #2
        LDA [<3],Y          ; ptr_bank
        REP #$20
        AND #$00FF
        TAX                 ; X = ptr_bank
        PLA                 ; A = ptr_lo
        PLD
        PLY                 ; drop handle_lo
        PLY                 ; drop handle_hi
        RTL
_fail   PLA
        PLA
        LDA #0
        TAX
        RTL
        ENDP
;=======================================================================
; FREE  ~free
; Args: ptr(4)    [stack: ret(3) ptr_lo(2) ptr_hi(2)]
; Returns: void (no meaningful return value)
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;=======================================================================
~free   START
        LDA 4,S             ; ptr_lo
        ORA 6,S             ; ptr_hi
        BEQ _done
        PEA $0000           ; FindHandle result space (high)
        PEA $0000           ; FindHandle result space (low)
        LDA 10,S            ; ptr_hi (was 6,S; +4)
        PHA
        LDA 10,S            ; ptr_lo (was 4,S; +6)
        PHA
        LDX #$1A02          ; FindHandle
        JSL $E10000
        BCS _fhfail
        LDX #$1002          ; DisposeHandle (consumes 4-byte handle on stack)
        JSL $E10000
        BRA _done
_fhfail PLA
        PLA
_done   RTL
        ENDP
;=======================================================================
; EXIT  ~exit
; Args: status(2)  [stack: ret(3) status(2)]
; Does not return — terminates program via GS/OS QuitGS
; ABI => A   args 2 · SP +0 · CALLER removes the 2 argument bytes
;            result: does not return
;=======================================================================
~exit   START
; Shut down SANE
        LDX #$030A           ; SANEShutDown
        JSL $E10000
; GS/OS QuitGS
        JSL $E100A8
        DC  I2'$2029'
        DC  I4'_qparms'
        BRK $FF              ; fallback
_qparms ANOP
        DC  I2'2'
        DC  I4'0'
        DC  I2'0'
        ENDP

;=======================================================================
; C STANDARD LIBRARY: STRING/MEMORY FUNCTIONS
;
; These follow the C calling convention for PC_CUP:
;   - Args pushed right-to-left by caller (on stack above 3-byte ret addr)
;   - Function returns result in A (word) or A:X (pointer)
;   - Function does NOT clean up args — caller does that
;   - RTL to return
;=======================================================================

;=======================================================================
; STRLEN  ~strlen
; Args: ptr(4)    [stack: ret(3) ptr_lo(2) ptr_hi(2)]
; Returns: length in A (word)
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: A = length (word)
;=======================================================================
~strlen START
        PHD
        TSC
        TCD                 ; <6 = ptr (4,S before PHD)
        LDY #0
_loop   SEP #$20
        LDA [<6],Y
        REP #$20
        AND #$00FF
        BEQ _done
        INY
        BRA _loop
_done   PLD
        TYA
        RTL
        ENDP
;=======================================================================
; STRCMP  ~strcmp
; Args: a(4) b(4)    [stack: ret(3) a_lo(2) a_hi(2) b_lo(2) b_hi(2)]
; Returns: <0 / 0 / >0 in A (signed word)
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: A = signed word (<0 / 0 / >0)
;=======================================================================
~strcmp START
        PHD
        TSC
        TCD                 ; <6 = a, <10 = b
        LDY #0
_loop   SEP #$20
        LDA [<6],Y
        SEC
        SBC [<10],Y
        BNE _diff
        LDA [<6],Y
        REP #$20
        AND #$00FF
        BEQ _equal
        INY
        BRA _loop
_diff   REP #$20
        BCS _pos
        PLD
        LDA #$FFFF
        RTL
_pos    PLD
        LDA #1
        RTL
_equal  PLD
        LDA #0
        RTL
        ENDP
;=======================================================================
; STRCPY  ~strcpy
; Args: dst(4) src(4)  [stack: ret(3) dst_lo(2) dst_hi(2) src_lo(2) src_hi(2)]
; Returns: dst in A (low) / X (high)
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: A = dst low word, X = dst bank
;=======================================================================
~strcpy START
        PHD
        TSC
        TCD                 ; <6 = dst, <10 = src
        LDY #0
_loop   SEP #$20
        LDA [<10],Y
        STA [<6],Y
        BEQ _null
        REP #$20
        INY
        BRA _loop
_null   REP #$20
        LDX <8              ; dst_hi
        LDA <6              ; dst_lo
        PLD
        RTL
        ENDP
;=======================================================================
; MEMCPY  ~memcpy
; Args: dst(4) src(4) n(2)
; Stack: ret(3) dst_lo(2) dst_hi(2) src_lo(2) src_hi(2) n(2)
; Returns: dst in A (low) / X (high)
; ABI => A   args 10 · SP +0 · CALLER removes the 10 argument bytes
;            result: A = dst low word, X = dst bank
;=======================================================================
~memcpy START
        PHD
        TSC
        TCD                 ; <6 = dst, <10 = src, <14 = n
        LDA <14
        BEQ _done
        TAX
        LDY #0
_loop   SEP #$20
        LDA [<10],Y
        STA [<6],Y
        REP #$20
        INY
        DEX
        BNE _loop
_done   LDX <8              ; dst_hi
        LDA <6              ; dst_lo
        PLD
        RTL
        ENDP
;=======================================================================
; MEMSET  ~memset
; Args: dst(4) c(2) n(2)
; Stack: ret(3) dst_lo(2) dst_hi(2) c(2) n(2)
; Returns: dst in A (low) / X (high)
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: A = dst low word, X = dst bank
;=======================================================================
~memset START
        PHD
        TSC
        TCD                 ; <6 = dst, <10 = c, <12 = n
        LDA <12
        BEQ _done
        TAX
        LDY #0
        SEP #$20
        LDA <10
_loop   STA [<6],Y
        INY
        DEX
        BNE _loop
        REP #$20
_done   LDX <8              ; dst_hi
        LDA <6              ; dst_lo
        PLD
        RTL
        ENDP
;=======================================================================
; MEMCPY32 - C size_t-width entry point; legacy ~memcpy stays 16-bit.
; Args: dst(4) src(4) n(4). Advance bank bytes whenever Y wraps so a copy
; longer than 64K continues at the next byte instead of repeating data.
; ABI => A   args 12 · SP +0 · CALLER removes the 12 argument bytes
;            result: A = original dst low word, X = original dst bank
;=======================================================================
~memcpy32 START
        PHD
        TSC
        SEC
        SBC #12
        TCS
        INC A
        TCD
        LDA 18,S            ; dst_lo
        STA <0
        LDA 20,S            ; dst_hi
        STA <2
        LDA 22,S            ; src_lo
        STA <4
        LDA 24,S            ; src_hi
        STA <6
        LDA 26,S            ; count_lo
        STA <8
        LDA 28,S            ; count_hi
        STA <10
        ORA <8
        BEQ _done
        LDY #0
_loop   SEP #$20
        LDA [<4],Y
        STA [<0],Y
        REP #$20
        LDA <8
        BNE _declo
        DEC <10
_declo  DEC <8
        LDA <8
        ORA <10
        BEQ _done
        INY
        BNE _loop
        INC <2
        INC <6
        BRA _loop
_done   LDA 20,S            ; original dst_hi
        TAX
        LDA 18,S            ; original dst_lo
        TAY
        TSC
        CLC
        ADC #12
        TCS
        PLD
        TYA
        RTL
        ENDP
;=======================================================================
; MEMSET32 - C size_t-width entry point; legacy ~memset stays 16-bit.
; Args: dst(4) c(2) n(4). Character conversion is to unsigned char.
; ABI => A   args 10 · SP +0 · CALLER removes the 10 argument bytes
;            result: A = original dst low word, X = original dst bank
;=======================================================================
~memset32 START
        PHD
        TSC
        SEC
        SBC #10
        TCS
        INC A
        TCD
        LDA 16,S            ; dst_lo
        STA <0
        LDA 18,S            ; dst_hi
        STA <2
        LDA 20,S            ; value
        STA <4
        LDA 22,S            ; count_lo
        STA <6
        LDA 24,S            ; count_hi
        STA <8
        ORA <6
        BEQ _done
        LDY #0
_loop   SEP #$20
        LDA <4
        STA [<0],Y
        REP #$20
        LDA <6
        BNE _declo
        DEC <8
_declo  DEC <6
        LDA <6
        ORA <8
        BEQ _done
        INY
        BNE _loop
        INC <2
        BRA _loop
_done   LDA 18,S            ; original dst_hi
        TAX
        LDA 16,S            ; original dst_lo
        TAY
        TSC
        CLC
        ADC #10
        TCS
        PLD
        TYA
        RTL
        ENDP
;***********************************************************************
;*                                                                     *
;*  PASCAL STRING FUNCTIONS (Tier 1)                                   *
;*                                                                     *
;***********************************************************************

;=======================================================================
; ~CONCAT - Concatenate two Pascal strings
; Stack: ret(3) src_ptr(4) dst_ptr(4)
; Appends src string to dst string in-place (dst must have capacity).
; No return value (void).
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: none -- dst modified in place
;=======================================================================
~CONCAT START
; Same DP-convention pattern as ~WriteString/~BLKMOV/~SET*: PHD/TCD
; so [<0]/[<4]-style indirects work on our private _src/_dst pointers.
; DP layout: _dst @0..3, _src @4..7, _dlen @8, _slen @9, _di @10..11,
;            _si @12..13, _cnt @14..15.
        PHD
        LDA #_dst
        TCD
        LDA 10,S            ; (8,S after PHD bumped 2) dst_lo
        STA <0
        LDA 12,S
        STA <2
        LDA 6,S              ; src_lo
        STA <4
        LDA 8,S
        STA <6
        SEP #$20
        LDA [<0]
        STA <8               ; dlen
        LDA [<4]
        STA <9               ; slen
        REP #$20
        LDA <8
        AND #$00FF
        CLC
        ADC #1
        STA <10              ; di = dlen + 1
        LDA #1
        STA <12              ; si = 1
        LDA <9
        AND #$00FF
        BEQ _done            ; empty source
        STA <14              ; cnt
_loop   LDY <12              ; LDY _si
        SEP #$20
        LDA [<4],Y           ; LDA [_src],Y
        REP #$20
        LDY <10              ; LDY _di
        SEP #$20
        STA [<0],Y           ; STA [_dst],Y
        REP #$20
        INC <12              ; INC _si
        INC <10              ; INC _di
        DEC <14              ; DEC _cnt
        BNE _loop
_done   SEP #$20
        LDA <8               ; dlen
        CLC
        ADC <9               ; + slen
        STA [<0]             ; new dst length
        REP #$20
        PLD
        RTL
_dst    DS  4
_src    DS  4
_dlen   DS  1
_slen   DS  1
_di     DS  2
_si     DS  2
_cnt    DS  2
        ENDP

;=======================================================================
; ~COPY - Extract substring (Pascal copy function)
; Stack on entry: ret(3) count(2) index(2) src_ptr(4)
; copy(s, index, count) returns a new string
; Result string written to static buffer; pointer returned in A/X.
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: A/X = address of a STATIC 256-byte buffer
; NOTE  the result buffer is static: a second ~COPY overwrites the first
;       result.  copy(copy(s,1,4),1,2) aliases.
;=======================================================================
~COPY   START
; PHD/TCD wrap so [<0] indirect-long works on our private _src ptr.
; DP layout: _src @0..3, _idx @4..5, _cnt @6..7, _slen @8..9,
;            _si @10..11, _di @12..13.  _buf stays absolute (the
;            result pointer needs to be a stable cross-call address).
        PHD
        LDA #_src
        TCD
        LDA 10,S             ; src_lo
        STA <0
        LDA 12,S
        STA <2
        LDA 8,S              ; index
        STA <4
        LDA 6,S              ; count
        STA <6
; Read source length
        SEP #$20
        LDA [<0]
        REP #$20
        AND #$00FF
        STA <8
; Clamp index: if index > slen, result is empty
        LDA <4
        CMP <8
        BEQ _clamp_ok
        BCC _clamp_ok
        SEP #$20
        STZ _buf
        REP #$20
        BRA _return
_clamp_ok ANOP
; Clamp count: if index + count - 1 > slen, count = slen - index + 1
        LDA <4
        CLC
        ADC <6
        SEC
        SBC #1
        CMP <8
        BEQ _cnt_ok
        BCC _cnt_ok
        LDA <8
        SEC
        SBC <4
        INC A
        STA <6
_cnt_ok ANOP
; Copy src[index..index+count-1] to buf[1..count]
        LDA <6
        BEQ _empty
        TAX                 ; X = count
        LDA <4
        STA <10              ; source index
        LDA #1
        STA <12              ; dest index
_loop   LDY <10
        SEP #$20
        LDA [<0],Y
        REP #$20
        LDY <12
        SEP #$20
        STA _buf,Y
        REP #$20
        INC <10
        INC <12
        DEX
        BNE _loop
; Set result length
        SEP #$20
        LDA <6
        STA _buf
        REP #$20
        BRA _return
_empty  SEP #$20
        STZ _buf
        REP #$20
_return ANOP
        PLD
; Return result pointer in A/X (caller cleans params via CUP)
        LDX #0
        LDA #_buf
        RTL
_src    DS  4
_idx    DS  2
_cnt    DS  2
_slen   DS  2
_si     DS  2
_di     DS  2
_buf    DS  256
        ENDP

;=======================================================================
; ~POS - Find position of pattern in source string
; Stack on entry: ret(3) source_ptr(4) pattern_ptr(4)
; pos(pattern, source) returns index (1-based) or 0 if not found
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: A = 1-based index, or 0 if not found
; CORR  the old header read `-> result(2)`; the result is in A, and the caller
;       removes the 8 argument bytes.
;=======================================================================
~POS    START
; PHD/TCD wrap so [<0]/[<4] indirect-long works on private _pat/_src.
; DP layout: _pat@0..3, _src@4..7, _plen@8, _slen@9, _plen16@10..11,
;            _slen16@12..13, _limit@14..15, _i@16..17, _j@18..19,
;            _ch@20.
        PHD
        LDA #_pat
        TCD
        LDA 10,S             ; pattern_lo
        STA <0
        LDA 12,S
        STA <2
        LDA 6,S              ; source_lo
        STA <4
        LDA 8,S
        STA <6
        SEP #$20
        LDA [<0]
        STA <8               ; plen
        LDA [<4]
        STA <9               ; slen
        REP #$20
        LDA <8
        AND #$00FF
        BEQ _notfound
        STA <10              ; plen16
        LDA <9
        AND #$00FF
        STA <12              ; slen16
        LDA <10
        CMP <12
        BEQ _scan
        BCS _notfound
_scan   LDA <12
        SEC
        SBC <10
        INC A
        STA <14              ; limit
        LDA #1
        STA <16              ; i
_outer  LDA <16
        CMP <14
        BEQ _try
        BCS _notfound
_try    ANOP
        LDA #1
        STA <18              ; j
_inner  LDA <18
        CMP <10
        BEQ _cmpch
        BCS _found
_cmpch  LDY <18
        SEP #$20
        LDA [<0],Y
        STA <20              ; ch
        REP #$20
        LDA <16
        CLC
        ADC <18
        SEC
        SBC #1
        TAY
        SEP #$20
        LDA [<4],Y
        CMP <20
        REP #$20
        BNE _next_i
        INC <18
        BRA _inner
_next_i INC <16
        BRA _outer
_found
        LDA <16              ; read i BEFORE PLD restores DP
        PLD
        BRA _ret
_notfound
        PLD
        LDA #0
_ret
        RTL
_pat    DS  4
_src    DS  4
_plen   DS  1
_slen   DS  1
_plen16 DS  2
_slen16 DS  2
_limit  DS  2
_i      DS  2
_j      DS  2
_ch     DS  1
        ENDP

;=======================================================================
; ~INSERT - Insert source string into dest at position
; Stack: ret(3) index(2) dst_ptr(4) src_ptr(4)
; insert(source, dest, index) - modifies dest in place
; ABI => A   args 10 · SP +0 · CALLER removes the 10 argument bytes
;            result: none
;=======================================================================
~INSERT START
        PHD                 ; save caller's DP
        LDA #_src
        TCD                 ; DP = _src (so _dst at <4)
        LDA 12,S            ; src_lo (was 10,S; +2 from PHD)
        STA <0
        LDA 14,S            ; src_hi
        STA <2
        LDA 8,S             ; dst_lo
        STA <4
        LDA 10,S            ; dst_hi
        STA <6
        LDA 6,S             ; index (was 4,S)
        STA _idx
; Read lengths
        SEP #$20
        LDA [<0]            ; was [_src]
        STA _slen
        LDA [<4]            ; was [_dst]
        STA _dlen
        REP #$20
        LDA _slen
        AND #$00FF
        BEQ _done
        STA _slen16
        LDA _dlen
        AND #$00FF
        STA _dlen16
; Shift dst[index..dlen] right by slen positions (backwards)
        LDA _dlen16
        STA _i
_shift  LDA _i
        CMP _idx
        BCC _shifted
        LDY _i
        SEP #$20
        LDA [<4],Y          ; was [_dst],Y — load dst[i] into A_low
        REP #$20
        PHA                 ; preserve loaded byte across the index calc
                            ; (without PHA, TYA below overwrites A_low
                            ; with Y=i; subsequent STA then writes the
                            ; INDEX VALUE to dst[i+slen] instead of the
                            ; original character — shift turns into a
                            ; broken arithmetic-leak.  Latent bug for the
                            ; lifetime of ~INSERT until exec_string_ops
                            ; fixture surfaced it.)
        TYA
        CLC
        ADC _slen16
        TAY
        PLA                 ; restore loaded byte
        SEP #$20
        STA [<4],Y          ; was [_dst],Y — store byte at dst[i+slen]
        REP #$20
        DEC _i
        BRA _shift
_shifted ANOP
; Copy src[1..slen] to dst[index..index+slen-1]
        LDA #1
        STA _si
        LDA _idx
        STA _di
        LDA _slen16
        STA _cnt
_copy   LDY _si
        SEP #$20
        LDA [<0],Y          ; was [_src],Y
        REP #$20
        LDY _di
        SEP #$20
        STA [<4],Y          ; was [_dst],Y
        REP #$20
        INC _si
        INC _di
        DEC _cnt
        BNE _copy
; Update length
        SEP #$20
        LDA _dlen
        CLC
        ADC _slen
        STA [<4]            ; was [_dst]
        REP #$20
_done   PLD                 ; restore caller's DP
; CUP handler cleans args
        RTL
_src    DS  4
_dst    DS  4
_idx    DS  2
_slen   DS  1
_dlen   DS  1
_slen16 DS  2
_dlen16 DS  2
_i      DS  2
_si     DS  2
_di     DS  2
_cnt    DS  2
        ENDP

;=======================================================================
; ~DELETE - Delete characters from string
; Stack: ret(3) count(2) index(2) str_ptr(4)
; delete(s, index, count) - modifies s in place
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: none
;=======================================================================
~DELETE START
        PHD                 ; save caller's DP
        LDA #_str
        TCD                 ; DP = _str
        LDA 10,S            ; str_lo (was 8,S; +2 from PHD)
        STA <0
        LDA 12,S            ; str_hi
        STA <2
        LDA 8,S             ; index (was 6,S)
        STA _idx
        LDA 6,S             ; count (was 4,S)
        STA _cnt
; Read length
        SEP #$20
        LDA [<0]            ; was [_str]
        REP #$20
        AND #$00FF
        STA _slen
; Validate: if index > slen, do nothing
        LDA _idx
        CMP _slen
        BEQ _ok
        BCS _done
_ok     ANOP
; Clamp count
        LDA _idx
        CLC
        ADC _cnt
        SEC
        SBC #1
        CMP _slen
        BEQ _cnt_ok
        BCC _cnt_ok
        LDA _slen
        SEC
        SBC _idx
        INC A
        STA _cnt
_cnt_ok ANOP
; Shift str[index+count..slen] left by count positions
        LDA _idx
        CLC
        ADC _cnt
        STA _si
        LDA _idx
        STA _di
_shift  LDA _si
        CMP _slen
        BEQ _cpy
        BCS _upd
_cpy    LDY _si
        SEP #$20
        LDA [<0],Y          ; was [_str],Y
        REP #$20
        LDY _di
        SEP #$20
        STA [<0],Y          ; was [_str],Y
        REP #$20
        INC _si
        INC _di
        BRA _shift
_upd    ANOP
; Update length
        LDA _slen
        SEC
        SBC _cnt
        SEP #$20
        STA [<0]            ; was [_str]
        REP #$20
_done   PLD                 ; restore caller's DP
; CUP handler cleans args
        RTL
_str    DS  4
_idx    DS  2
_cnt    DS  2
_slen   DS  2
_si     DS  2
_di     DS  2
        ENDP

;***********************************************************************
;*                                                                     *
;*  PASCAL MEMORY OPERATIONS (Tier 1)                                  *
;*                                                                     *
;***********************************************************************

;=======================================================================
; ~MOVELEFT - Copy bytes forward (like moveleft in Apple Pascal)
; Stack: ret(3) count(2) dst_ptr(4) src_ptr(4)
; moveleft(source, dest, count)
; ABI => A   args 10 · SP +0 · CALLER removes the 10 argument bytes
;            result: none
;=======================================================================
~MOVELEFT START
        PHD
        TSC
        TCD                 ; <6 = count, <8 = dst, <12 = src
        LDA <6
        BEQ _done
        TAX
        LDY #0
_loop   SEP #$20
        LDA [<12],Y
        STA [<8],Y
        REP #$20
        INY
        DEX
        BNE _loop
_done   PLD
        RTL
        ENDP
;=======================================================================
; ~MOVERIGHT - Copy bytes backward (overlapping safe)
; Stack: ret(3) count(2) dst_ptr(4) src_ptr(4)
; moveright(source, dest, count)
; ABI => A   args 10 · SP +0 · CALLER removes the 10 argument bytes
;            result: none
;=======================================================================
~MOVERIGHT START
        PHD
        TSC
        TCD                 ; <6 = count, <8 = dst, <12 = src
        LDA <6
        BEQ _done
        TAX
        TAY
        DEY
_loop   SEP #$20
        LDA [<12],Y
        STA [<8],Y
        REP #$20
        DEY
        DEX
        BNE _loop
_done   PLD
        RTL
        ENDP
;=======================================================================
; ~FILLCHAR - Fill memory with a byte value
; Stack: ret(3) ch(2) count(2) dst_ptr(4)
; fillchar(dest, count, ch)
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: none
;=======================================================================
~FILLCHAR START
        PHD
        TSC
        TCD                 ; <6 = ch, <8 = count, <10 = dst
        LDA <8
        BEQ _done
        TAX
        LDY #0
        LDA <6
        SEP #$20
_loop   STA [<10],Y
        INY
        DEX
        BNE _loop
        REP #$20
_done   PLD
        RTL
        ENDP
;***********************************************************************
;*                                                                     *
;*  PASCAL UTILITY BUILT-INS (Tier 2)                                  *
;*                                                                     *
;***********************************************************************

;=======================================================================
; ~RandSeed - Global random seed (shared between ~RANDOM and ~RANDOMIZE)
; ABI  data segment -- 2-byte global; no calling convention.
;=======================================================================
~RandSeed START
        DC  I2'$ACE1'
        ENDP

;=======================================================================
; ~RANDOM - Return pseudo-random integer (0..32767)
; Stack on entry: ret(3)
; No params, returns result in A register.
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: A = 0..32767
;=======================================================================
~RANDOM START
        LDA >~RandSeed
        ASL A
        ASL A
        ASL A
        CLC
        ADC >~RandSeed      ; seed * 9 (cheap LCG approximation)
        EOR #$B235
        CLC
        ADC #12345
        STA >~RandSeed
        AND #$7FFF          ; ensure positive (0..32767)
        RTL
        ENDP

;=======================================================================
; ~RANDOMIZE - Seed random number generator
; Stack on entry: ret(3)
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: none
;=======================================================================
~RANDOMIZE START
; Use stack pointer XOR'd with a constant as entropy source
        TSC
        EOR #$5A5A
        STA >~RandSeed
        RTL
        ENDP

;***********************************************************************
;*                                                                     *
;*  PASCAL FILE I/O RUNTIME                                            *
;*  GS/OS-based file operations for Pascal assign/reset/rewrite/close  *
;*  and file-directed read/write.                                      *
;*                                                                     *
;***********************************************************************

;=======================================================================
; ~FSetOutput - Set file I/O context for write/read redirection
; Stack on entry: ret(3) fcb_ptr(4)
; Stores the FCB pointer in the global ~IOFile variable.
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;=======================================================================
~FSetOutput START
        LDA 4,S
        STA >~IOFile
        LDA 6,S
        STA >~IOFile+2
; CUP handler cleans args
        RTL
        ENDP

;=======================================================================
; ~FResetIO - Clear file I/O context (restore console I/O)
; Stack on entry: ret(3)
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: none
;=======================================================================
~FResetIO START
        LDA #0
        STA >~IOFile
        STA >~IOFile+2
        RTL
        ENDP

;=======================================================================
; ~ASSIGN - Associate a filename with a file variable
; Stack on entry: ret(3) file_var_ptr(4) name_ptr(4)
; Allocates a 78-byte FCB, copies the Pascal string filename into
; GS/OS string format, and stores the FCB pointer into the file variable.
;
; FCB layout (78 bytes):
;   +0  refnum(2) +2 mode(2) +4 eof_flag(2) +6 ioerror(2)
;   +8  text_flag(2) +10 comp_size(2)
;   +12 name_len(2) +14 name_chars(64)
; ABI => A   args 8 · SP +0 · CALLER removes the 8 argument bytes
;            result: none
;
; Ledger RT-02, FIXED 2026-08-29.  This routine used to dereference an
; ABSOLUTE private label with `LDA [_x]` / `STA [_x],Y`.  The 65816 has no
; absolute-indirect-long mode, so the assembler encoded direct-page-
; indirect-long with a one-byte operand equal to the label's segment-
; relative offset -- and every compiled caller's TSC/TCD prologue
; (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S STACK FRAME, so
; the access landed in the caller's locals.  Listing evidence, before the
; fix: `1698  000058  87 5B  STA [_ptr]` -- $87 is STA [dp], operand $5B.
; It now uses the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern.
; asmiigs rejects a regression outright (ledger ASM-02).
;=======================================================================
~ASSIGN START
; Ledger RT-02.  This routine dereferenced _fvar/_name/_fcb with `LDA [_x]` and
; `STA [_x],Y` on ABSOLUTE labels.  The 65816 has no absolute-indirect-long mode,
; so the assembler encoded direct-page-indirect-long with a one-byte operand
; equal to the label's segment-relative offset -- and every compiled caller's
; TSC/TCD prologue (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S
; STACK FRAME, so all eight sites read and wrote the caller's locals.
;
; Three pointers are live at once here, so a per-site wrap would be eight
; PHD/TCD/PLD pairs.  Instead the whole routine runs under ONE DP window over
; its own contiguous private storage, the ~SCMP idiom:
;     DP layout: _fvar@0..3, _name@4..7, _fcb@8..11, _slen@12..13
; Argument reads are +2 from the original offsets because PHD pushed two bytes.
        PHD
        LDA #_fvar
        TCD
        LDA 6,S
        STA <0
        LDA 8,S
        STA <2
        LDA 10,S
        STA <4
        LDA 12,S
        STA <6
; Allocate FCB (78 bytes) via ~NEW (which saves and restores DP itself)
        PEA 78
        JSL ~NEW             ; returns ptr in A(lo) X(hi)
        STA <8
        STX <10
        PLA                  ; discard ~NEW's 2-byte size arg (direct JSL, not CUP)
; Zero-fill the FCB
        LDY #0
        TYA
_zero   STA [<8],Y
        INY
        INY
        CPY #78
        BCC _zero
; Set text_flag = 1 (default to text file)
        LDY #8
        LDA #1
        STA [<8],Y
; Copy Pascal string to GS/OS string format at FCB+12
; Pascal string: [length_byte][chars...]
; GS/OS string: [length_word][chars...]
        SEP #$20
        LDA [<4]             ; Pascal string length byte
        REP #$20
        AND #$00FF
        STA <12
; Store length word at FCB+12
        LDY #12
        STA [<8],Y
; Copy characters: FCB+14 <- name+1
        LDX #0
        LDY #14
_copy   CPX <12
        BGE _cdone
        PHY
        TXA
        INA                  ; offset = X + 1 (skip length byte)
        TAY
        SEP #$20
        LDA [<4],Y
        REP #$20
        PLY
        SEP #$20
        STA [<8],Y
        REP #$20
        INX
        INY
        BRA _copy
_cdone
; Store FCB pointer into file variable
        LDA <8
        STA [<0]
        LDY #2
        LDA <10
        STA [<0],Y
        PLD
; CUP handler cleans args
        RTL
_fvar   DS  4
_name   DS  4
_fcb    DS  4
_slen   DS  2
        ENDP

;=======================================================================
; ~RESET - Open file for reading
; Stack on entry: ret(3) file_var_ptr(4)
; Reads FCB pointer from file variable, uses filename in FCB to
; call GS/OS Open with requestAccess=1 (read-only).
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;
; Ledger RT-02, FIXED 2026-08-29.  This routine used to dereference an
; ABSOLUTE private label with `LDA [_x]` / `STA [_x],Y`.  The 65816 has no
; absolute-indirect-long mode, so the assembler encoded direct-page-
; indirect-long with a one-byte operand equal to the label's segment-
; relative offset -- and every compiled caller's TSC/TCD prologue
; (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S STACK FRAME, so
; the access landed in the caller's locals.  Listing evidence, before the
; fix: `1698  000058  87 5B  STA [_ptr]` -- $87 is STA [dp], operand $5B.
; It now uses the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern.
; asmiigs rejects a regression outright (ledger ASM-02).
;=======================================================================
~RESET  START
; Ledger RT-02: one DP window over the routine's own pointers, the ~SCMP idiom.
;     DP layout: _fvar@0..3, _fcb@4..7
; The GS/OS parameter blocks are addressed with `>` (long absolute) so they stay
; independent of DP -- inside the window a bare `STA _op+4` would be a candidate
; for direct-page encoding, which is the same trap this defect is about.
        PHD
        LDA #_fvar
        TCD
        LDA 6,S
        STA <0
        LDA 8,S
        STA <2
; Load FCB pointer from file variable
        LDA [<0]
        STA <4
        LDY #2
        LDA [<0],Y
        STA <6
; Set up GS/OS Open parameter block
; pathname pointer = FCB+12 (GS/OS string: length word + chars)
        LDA <4
        CLC
        ADC #12
        STA >_op+4           ; pathname pointer low
        LDA <6
        ADC #0
        STA >_op+6           ; pathname pointer high
        LDA #1               ; requestAccess = 1 (read)
        STA >_op+8
; GS/OS Open
        JSL $E100A8
        DC  I2'$2010'        ; Open
        DC  I4'_op'
        BCC _ok
        STA >~IOError
        BRA _cleanup
_ok
; Store refnum in FCB+0
        LDA >_op+2           ; refNum from pblock
        STA [<4]
; Set mode = 1 (read)
        LDY #2
        LDA #1
        STA [<4],Y
; Clear eof_flag
        LDY #4
        LDA #0
        STA [<4],Y
; Enable newline mode for text files (CR = $0D)
        LDA >_op+2           ; refNum
        STA >_np+2           ; store in NewLine pblock
        JSL $E100A8
        DC  I2'$2011'        ; NewLine
        DC  I4'_np'
_cleanup
        PLD
; CUP handler cleans args
        RTL
_fvar   DS  4
_fcb    DS  4
_op     DC  I2'3'            ; pCount = 3 (refNum, pathname, requestAccess)
        DC  I2'0'            ; refNum (result)
        DC  I4'0'            ; pathname (filled in)
        DC  I2'0'            ; requestAccess (filled in)
_np     DC  I2'3'            ; pCount = 3
        DC  I2'0'            ; refNum (filled in)
        DC  I2'$00FF'        ; enableMask (all bits)
        DC  I2'$000D'        ; newlineChar (CR)
        ENDP

;=======================================================================
; ~REWRITE - Create and open file for writing
; Stack on entry: ret(3) file_var_ptr(4)
; Creates file (ignoring "already exists" error), opens for writing,
; truncates to zero length via SetEOF.
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;
; Ledger RT-02, FIXED 2026-08-29.  This routine used to dereference an
; ABSOLUTE private label with `LDA [_x]` / `STA [_x],Y`.  The 65816 has no
; absolute-indirect-long mode, so the assembler encoded direct-page-
; indirect-long with a one-byte operand equal to the label's segment-
; relative offset -- and every compiled caller's TSC/TCD prologue
; (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S STACK FRAME, so
; the access landed in the caller's locals.  Listing evidence, before the
; fix: `1698  000058  87 5B  STA [_ptr]` -- $87 is STA [dp], operand $5B.
; It now uses the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern.
; asmiigs rejects a regression outright (ledger ASM-02).
;=======================================================================
~REWRITE START
; Ledger RT-02: one DP window over the routine's own pointers, the ~SCMP idiom.
;     DP layout: _fvar@0..3, _fcb@4..7
; GS/OS parameter blocks are addressed with `>` so they stay DP-independent.
        PHD
        LDA #_fvar
        TCD
        LDA 6,S
        STA <0
        LDA 8,S
        STA <2
; Load FCB pointer from file variable
        LDA [<0]
        STA <4
        LDY #2
        LDA [<0],Y
        STA <6
; Set up pathname pointer = FCB+12
        LDA <4
        CLC
        ADC #12
        STA >_cp+2           ; Create pathname
        STA >_op+4           ; Open pathname
        LDA <6
        ADC #0
        STA >_cp+4           ; Create pathname high
        STA >_op+6           ; Open pathname high
; GS/OS Create (may fail with $0047 "duplicate filename" — that's OK)
        JSL $E100A8
        DC  I2'$2001'        ; Create
        DC  I4'_cp'
; Ignore error — file may already exist
; GS/OS Open for writing
        LDA #2               ; requestAccess = 2 (write)
        STA >_op+8
        JSL $E100A8
        DC  I2'$2010'        ; Open
        DC  I4'_op'
        BCC _ok
        STA >~IOError
        BRA _cleanup
_ok
; Store refnum in FCB+0
        LDA >_op+2
        STA [<4]
; Set mode = 2 (write)
        LDY #2
        LDA #2
        STA [<4],Y
; Clear eof_flag
        LDY #4
        LDA #0
        STA [<4],Y
; Truncate file: SetEOF to 0
        LDA >_op+2           ; refNum
        STA >_ep+2
        JSL $E100A8
        DC  I2'$2018'        ; SetEOF
        DC  I4'_ep'
_cleanup
        PLD
; CUP handler cleans args
        RTL
_fvar   DS  4
_fcb    DS  4
_cp     DC  I2'1'            ; pCount = 1 (pathname only for Create)
        DC  I4'0'            ; pathname (filled in)
_op     DC  I2'3'            ; pCount = 3
        DC  I2'0'            ; refNum (result)
        DC  I4'0'            ; pathname (filled in)
        DC  I2'0'            ; requestAccess (filled in)
_ep     DC  I2'3'            ; pCount = 3 (refNum, base, displacement)
        DC  I2'0'            ; refNum (filled in)
        DC  I2'0'            ; base = 0 (absolute)
        DC  I4'0'            ; displacement = 0 (truncate)
        ENDP

;=======================================================================
; ~CLOSE - Close an open file
; Stack on entry: ret(3) file_var_ptr(4)
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: none
;
; Ledger RT-02, FIXED 2026-08-29.  This routine used to dereference an
; ABSOLUTE private label with `LDA [_x]` / `STA [_x],Y`.  The 65816 has no
; absolute-indirect-long mode, so the assembler encoded direct-page-
; indirect-long with a one-byte operand equal to the label's segment-
; relative offset -- and every compiled caller's TSC/TCD prologue
; (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S STACK FRAME, so
; the access landed in the caller's locals.  Listing evidence, before the
; fix: `1698  000058  87 5B  STA [_ptr]` -- $87 is STA [dp], operand $5B.
; It now uses the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern.
; asmiigs rejects a regression outright (ledger ASM-02).
;=======================================================================
~CLOSE  START
; Ledger RT-02: one DP window over the routine's own pointers, the ~SCMP idiom.
;     DP layout: _fvar@0..3, _fcb@4..7
        PHD
        LDA #_fvar
        TCD
        LDA 6,S
        STA <0
        LDA 8,S
        STA <2
; Load FCB pointer from file variable
        LDA [<0]
        STA <4
        LDY #2
        LDA [<0],Y
        STA <6
; Get refnum from FCB+0
        LDA [<4]
        STA >_clp+2          ; refNum in Close pblock
; GS/OS Close
        JSL $E100A8
        DC  I2'$2014'        ; Close
        DC  I4'_clp'
        BCC _ok
        STA >~IOError
_ok
; Set refnum = 0 and mode = 0 in FCB
        LDA #0
        STA [<4]             ; refnum = 0
        LDY #2
        STA [<4],Y           ; mode = 0 (closed)
        PLD
; CUP handler cleans args
        RTL
_fvar   DS  4
_fcb    DS  4
_clp    DC  I2'1'            ; pCount = 1
        DC  I2'0'            ; refNum (filled in)
        ENDP

;=======================================================================
; ~FEOF - Test end-of-file
; Stack on entry: ret(3) fcb_ptr(4)
; Compares GetMark position with GetEOF size.
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: A = 1 or 0
; CORR  the old header said the boolean was `pushed`.  It is not: it is
;       returned in A and the caller removes the 4 argument bytes.
;
; Ledger RT-02, FIXED 2026-08-29.  This routine used to dereference an
; ABSOLUTE private label with `LDA [_x]` / `STA [_x],Y`.  The 65816 has no
; absolute-indirect-long mode, so the assembler encoded direct-page-
; indirect-long with a one-byte operand equal to the label's segment-
; relative offset -- and every compiled caller's TSC/TCD prologue
; (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S STACK FRAME, so
; the access landed in the caller's locals.  Listing evidence, before the
; fix: `1698  000058  87 5B  STA [_ptr]` -- $87 is STA [dp], operand $5B.
; It now uses the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern.
; asmiigs rejects a regression outright (ledger ASM-02).
;=======================================================================
~FEOF   START
; Ledger RT-02: DP window over _fcb; the pblocks stay long-addressed.
        PHD
        LDA #_fcb
        TCD
        LDA 6,S
        STA <0
        LDA 8,S
        STA <2
; Get refnum from FCB+0
        LDA [<0]
        STA >_gm+2          ; GetMark refNum
        STA >_ge+2          ; GetEOF refNum
; Also check the eof_flag first
        LDY #4
        LDA [<0],Y
        BNE _iseof
; GS/OS GetMark
        JSL $E100A8
        DC  I2'$2017'        ; GetMark
        DC  I4'_gm'
        BCS _iseof           ; error = treat as EOF
; GS/OS GetEOF
        JSL $E100A8
        DC  I2'$2019'        ; GetEOF
        DC  I4'_ge'
        BCS _iseof           ; error = treat as EOF
; Compare: if mark >= eof then EOF
        LDA >_gm+4+2        ; mark high word
        CMP >_ge+4+2        ; eof high word
        BCC _noteof          ; mark_hi < eof_hi → not EOF
        BNE _iseof           ; mark_hi > eof_hi → EOF
        LDA >_gm+4          ; mark low word
        CMP >_ge+4          ; eof low word
        BCC _noteof          ; mark < eof → not EOF
_iseof
; Result in A — CUP handler cleans args + pushes result
        PLD
        LDA #1
        RTL
_noteof
        PLD
        LDA #0
        RTL
_fcb    DS  4
_gm     DC  I2'2'            ; pCount = 2
        DC  I2'0'            ; refNum
        DC  I4'0'            ; position (result)
_ge     DC  I2'2'            ; pCount = 2
        DC  I2'0'            ; refNum
        DC  I4'0'            ; eof (result)
        ENDP

;=======================================================================
; ~FEOLN - Test end-of-line (text files)
; Stack on entry: ret(3) fcb_ptr(4)
; Peeks at next byte. If CR ($0D) or at EOF, returns true.
; Uses GS/OS Read to peek, then SetMark to back up.
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: A = 1 or 0
; CORR  the old header said the boolean was `pushed`.  It is not: it is
;       returned in A and the caller removes the 4 argument bytes.
;
; Ledger RT-02, FIXED 2026-08-29.  This routine used to dereference an
; ABSOLUTE private label with `LDA [_x]` / `STA [_x],Y`.  The 65816 has no
; absolute-indirect-long mode, so the assembler encoded direct-page-
; indirect-long with a one-byte operand equal to the label's segment-
; relative offset -- and every compiled caller's TSC/TCD prologue
; (libs/libcg/src/gen.c) leaves DP pointing at the CALLER'S STACK FRAME, so
; the access landed in the caller's locals.  Listing evidence, before the
; fix: `1698  000058  87 5B  STA [_ptr]` -- $87 is STA [dp], operand $5B.
; It now uses the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern.
; asmiigs rejects a regression outright (ledger ASM-02).
;=======================================================================
~FEOLN  START
; Ledger RT-02: DP window over _fcb; the pblocks stay long-addressed.
        PHD
        LDA #_fcb
        TCD
        LDA 6,S
        STA <0
        LDA 8,S
        STA <2
; Get refnum from FCB+0
        LDA [<0]
        STA >_rp+2           ; Read refNum
        STA >_gm+2           ; GetMark refNum
        STA >_sm+2           ; SetMark refNum
; Save current position via GetMark
        JSL $E100A8
        DC  I2'$2017'        ; GetMark
        DC  I4'_gm'
        BCS _iseoln          ; error = treat as EOLN
; Read 1 byte (peek)
        JSL $E100A8
        DC  I2'$2012'        ; Read
        DC  I4'_rp'
        BCS _iseoln          ; error (likely EOF) = EOLN
; Check transferCount
        LDA >_rp+12          ; transferCount low
        BEQ _iseoln          ; 0 bytes = EOF = EOLN
; Restore position (seek back)
        LDA >_gm+4           ; saved position low
        STA >_sm+6           ; displacement low
        LDA >_gm+4+2         ; saved position high
        STA >_sm+6+2         ; displacement high
        JSL $E100A8
        DC  I2'$2016'        ; SetMark
        DC  I4'_sm'
; Check if peeked byte is CR
        LDA >_buf
        AND #$00FF
        CMP #$000D
        BEQ _iseoln
; Not EOLN — result in A, CUP handler cleans args + pushes result
        PLD
        LDA #0
        RTL
_iseoln
        PLD
        LDA #1
        RTL
_fcb    DS  4
_rp     DC  I2'4'            ; pCount = 4
        DC  I2'0'            ; refNum
        DC  I4'_buf'         ; dataBuffer
        DC  I4'1'            ; requestCount = 1
        DC  I4'0'            ; transferCount (result)
_gm     DC  I2'2'            ; pCount = 2
        DC  I2'0'            ; refNum
        DC  I4'0'            ; position (result)
_sm     DC  I2'3'            ; pCount = 3
        DC  I2'0'            ; refNum
        DC  I2'0'            ; base = 0 (absolute)
        DC  I4'0'            ; displacement (filled in)
_buf    DC  I1'0'
        ENDP

;=======================================================================
; ~IORESULT - Return and clear the last I/O error code
; Stack on entry: ret(3)
; No params, returns result in A register.
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: A = last I/O error code (the global is cleared as a side
;            effect)
;=======================================================================
~IORESULT START
        LDA >~IOError
; Clear the error (save A, zero error, restore A)
        PHA
        LDA #0
        STA >~IOError
        PLA
        RTL
        ENDP

;=======================================================================
; ~HALT - Terminate program immediately via GS/OS QuitGS
; Stack on entry: ret(3)
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;            result: does not return
;
; Ledger RT-07, fixed 2026-08-28.  ~HALT used to be defined TWICE in this
; file.  This is the definition that always shipped -- OMF segment 127,
; carrying CONST len=20 and the only GLOBAL sym=~HALT.  The other one
; contributed zero body bytes and no export, yet the assembler's MULTIDEF
; warning named IT as the frozen first-def, pointing every reader at the
; definition that did nothing.  It has been deleted.
;
; The two bodies were byte-identical, so the duplicate was benign BY
; COINCIDENCE: editing one and not the other would have changed program
; behaviour with no diagnostic.  That is the hazard ASM-05 describes on the
; assembler side, and this file was its only known instance in the tree.
;=======================================================================
~HALT START
        JSL $E100A8
        DC  I2'$2029'        ; QuitGS
        DC  I4'_qp'
        BRK $FF              ; should not reach here
_qp     DC  I2'2'            ; pCount = 2
        DC  I4'0'            ; pathname (NULL = default)
        DC  I2'0'            ; flags
        ENDP

;=======================================================================
; ~RETBUF - Stable scratch buffer for record-by-value function results.
; A function returning a record > 4 bytes copies its result here (in the
; epilogue, before its frame is reclaimed) and returns this address, so
; the result survives frame teardown and can be passed onward by address
; (e.g. as a by-value record argument). 256 bytes; must match
; PC_RETBUF_SIZE in apps/pciigs/src/sema.c. Pulled in by the linker only
; when referenced.
; ABI  data segment -- 256-byte static buffer; no calling convention.
;
; TWO HAZARDS, BOTH UNGUARDED:
;
; (1) THE SIZE MATCH IS NOT ENFORCED.  apps/pciigs/src/sema.c:135 declares
;     `#define PC_RETBUF_SIZE 256` and its comment says it must match the
;     DS below.  Nothing checks it -- no assertion, no generated header, no
;     test.  Changing either side alone is a silent buffer overrun.
;
; (2) IT IS STATIC, SO IT ALIASES.  apps/pciigs/src/sema.c:2653-2661 has a
;     record-returning callee copy its result here and return this address.
;     Two such results cannot be live at once: f(g(x)) with both returning
;     records, or a recursive record-returning function, has the inner call
;     overwrite the outer call's result.  ~COPY has the same shape.
;=======================================================================
; Ledger PC-10a (2026-08-30): pciigs NO LONGER REFERENCES THIS.  The compiler
; now emits its own `~PCRETBUF` at the size the program actually needs, which
; removed both the 256-byte cap and the hand-maintained agreement between this
; `DS` and PC_RETBUF_SIZE in sema.c.  Kept because the linker pulls it in only
; on reference and something outside this repository may still use it.
~RETBUF START
        DS  256
        ENDP

;=======================================================================
; ~CHRBUF - Two-byte scratch for a CHAR promoted to a one-character STRING.
; Ledger PC-07.  A one-character quoted literal is a CHAR token, and the
; string-assignment path block-moved from it as if the 2-byte immediate were
; an address; a CHAR *variable* assigned to a string had the same shape.
; pciigs now materialises `length=1, <char>` here and hands ~BLKMOV this
; address.  Layout is a Pascal short string: byte 0 = length, byte 1 = the
; character.
;
; Same aliasing caveat as ~RETBUF, and it is narrower in practice: the buffer
; is written and immediately consumed by the block move that follows it in the
; same statement, so two live values would require a char-to-string promotion
; nested inside another one, which the grammar does not produce.
; ABI  data segment -- 2-byte static buffer; no calling convention.
;=======================================================================
~CHRBUF START
        DS  2
        ENDP

;=======================================================================
; ~RealVal - A floating function's result, as SANE extended.  Ledger CG-11.
; The convention is ORCA/C's (Gen.pas GenRetRev; SysFloat fp.asm
; ~CDoubleRet): the callee stores its result here and returns the address,
; offset in A and bank in X.  The caller copies the ten bytes onto its stack
; straight after the call, so the buffer holds one value at a time.
; ABI  data segment -- 10-byte static buffer; no calling convention.
;=======================================================================
~RealVal START
        DS  10
        ENDP


;=======================================================================
; SaveDB / RestoreDB - MPW C's data-bank pair.  Ledger R-savedb.
; FolderPriv and Logon (C CDEVs) declare `extern unsigned SaveDB();` and
; `extern void RestoreDB();` and bracket their work with them: the Control
; Panel calls a CDEV with its own data bank.  The behaviour is Apple's
; (ToolBoxMisc/Teach/MacRez.asm, the Pascal pair Teach links): SaveDB sets
; the data bank to the program's data and returns the current one in the
; HIGH byte; RestoreDB sets the data bank from the high byte of its argument.
; These have C's ABI, as FolderPriv calls them (result in A; the caller
; removes the argument word).  The program's data bank is the bank this code
; runs in: the runtime loads into `main` with the program's data (R-lib-main),
; so PHK/PLB is MacRez's `lda #^ThisError` for a ~globals symbol.
;=======================================================================
; ABI => A   args 0 · SP +0 · CALLER removes the 0 argument bytes
;             result: A = the previous data bank in the high byte
SaveDB  START
        PHB
        PHB
        PLA
        AND #$FF00
        PHK
        PLB
        RTL
        ENDP

; ABI => A   args 2 · SP +0 · CALLER removes the 2 argument bytes
;             4,S: the data bank to set, in the high byte
RestoreDB START
        LDA 4,S
        PHA
        PLB
        PLB
        RTL
        ENDP

;=======================================================================
; Ledger R-logon-clib.  strncpy, toupper, tolower, c2pstr and p2cstr: the C
; library routines Logon (decision 9's C control panel) calls that MPW's CLib
; supplied.  <string.h>, <ctype.h> and <strings.h> already declare them.
; strncpy, toupper and tolower are the C standard's (C locale).  c2pstr and
; p2cstr are MPW C's: they convert a string in place between C's NUL-terminated
; form and Pascal's length byte, and return their argument.
; Each runs with the stack as its direct page (PHD / TSC / TCD), so it needs no
; static scratch and no particular code bank.
;=======================================================================

;=======================================================================
; STRNCPY  char *strncpy(char *dst, const char *src, size_t n)
; Copies at most n bytes; pads with NULs once src ends; writes no
; terminator when src is n bytes or longer.  An n of 64K or more copies $FFFF.
; Stack: ret(3) dst(4) src(4) n(4); after PHD/TCD dst is at <6, src at <10, n at <14
; ABI => A   args 12 · SP +0 · CALLER removes the 12 argument bytes
;            result: A = dst low word, X = dst bank
;=======================================================================
strncpy START
        PHD
        TSC
        TCD
        LDX <14             ; n, low word
        LDA <16             ; n, high word
        BEQ _n
        LDX #$FFFF
_n      LDY #0
        TXA
        BEQ _done
        SEP #$20
_copy   LDA [<10],Y
        STA [<6],Y
        BEQ _pad            ; copied the NUL: the rest is padding
        INY
        DEX
        BNE _copy
        BRA _done8
_pad    INY                 ; A (8-bit) is 0 here
        DEX
        BEQ _done8
        STA [<6],Y
        BRA _pad
_done8  REP #$20
_done   LDA <6
        LDX <8
        PLD
        RTL
        ENDP

;=======================================================================
; TOUPPER  int toupper(int c)   -- 'a'..'z' -> 'A'..'Z', else c
; ABI => A   args 2 · SP +0 · CALLER removes the 2 argument bytes
;            result: A = the converted character
;=======================================================================
toupper START
        LDA 4,S
        CMP #$0061
        BCC _r
        CMP #$007B
        BCS _r
        AND #$FFDF
_r      RTL
        ENDP

;=======================================================================
; TOLOWER  int tolower(int c)   -- 'A'..'Z' -> 'a'..'z', else c
; ABI => A   args 2 · SP +0 · CALLER removes the 2 argument bytes
;            result: A = the converted character
;=======================================================================
tolower START
        LDA 4,S
        CMP #$0041
        BCC _r
        CMP #$005B
        BCS _r
        ORA #$0020
_r      RTL
        ENDP

;=======================================================================
; C2PSTR  char *c2pstr(char *s)   -- C string to Pascal string, in place
; The bytes move up one and the length goes in front (255 if longer).
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: A = s low word, X = s bank
;=======================================================================
c2pstr  START
        PHD
        TSC
        TCD
        SEP #$20
        LDY #0
_len    LDA [<6],Y
        BEQ _have
        INY
        BNE _len
_have   TYX                 ; X = length
_shift  CPY #0
        BEQ _store
        DEY
        LDA [<6],Y
        INY
        STA [<6],Y
        DEY
        BRA _shift
_store  CPX #$0100
        BCC _ok
        LDX #$00FF
_ok     TXA                 ; 8-bit A takes X's low byte
        STA [<6],Y          ; Y = 0
        REP #$20
        LDA <6
        LDX <8
        PLD
        RTL
        ENDP

;=======================================================================
; P2CSTR  char *p2cstr(char *s)   -- Pascal string to C string, in place
; The bytes move down one over the length byte and a NUL ends them.
; ABI => A   args 4 · SP +0 · CALLER removes the 4 argument bytes
;            result: A = s low word, X = s bank
;=======================================================================
p2cstr  START
        PHD
        TSC
        TCD
        LDY #0
        LDA [<6],Y
        AND #$00FF
        TAX                 ; X = length
        BEQ _term
        SEP #$20
_shift  INY
        LDA [<6],Y
        DEY
        STA [<6],Y
        INY
        DEX
        BNE _shift
        REP #$20
_term   LDA #0              ; Y = length: the NUL goes there
        SEP #$20
        STA [<6],Y
        REP #$20
        LDA <6
        LDX <8
        PLD
        RTL
        ENDP

; Compact IRQ-safe form for -finline-const-mul=size|auto: same frame
; and ABI as the speed helper, without the power-of-two fast path.
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
~UDIV32C START
; In-place operands: the 4-byte stack frame holds only the remainder.
; D = S, and address S is overwritten by the next push (an interrupt
; frame), so the frame is addressed from <1: <1 rem_lo, <3 rem_hi.  The
; caller's operand slots are reached DP-relative: <10 b_lo, <12 b_hi,
; <14 a_lo, <16 a_hi.  The quotient is built directly in the a slot,
; which is where the result belongs.  (IRQ safety, as ~DIV32.)
        PHD
        TSC
        SEC
        SBC #4
        TCS
        TCD
        LDA <12             ; b_hi
        ORA <10             ; b_lo
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <14
        STZ <16
        BRA _done
_rt06   STZ <1              ; rem_lo = 0
        STZ <3              ; rem_hi = 0
        LDA <12             ; 16-bit divisor fast path?
        BNE _full32
_np2    LDA <16             ; 16-bit dividend too?
        BNE _div32_16
        LDA #0
        LDX #16
_d16    ASL <14
        ROL A
        BCS _s16
        CMP <10
        BCC _n16
_s16    SBC <10
        INC <14
_n16    DEX
        BNE _d16
        STA <1
        BRA _done
_div32_16 LDA #0
        LDX #16
_d32h   ASL <16
        ROL A
        BCS _s32h
        CMP <10
        BCC _n32h
_s32h   SBC <10
        INC <16
_n32h   DEX
        BNE _d32h
        LDX #16
_d32l   ASL <14
        ROL A
        BCS _s32l
        CMP <10
        BCC _n32l
_s32l   SBC <10
        INC <14
_n32l   DEX
        BNE _d32l
        STA <1
        BRA _done
_full32 LDX #32
_dloop  ASL <14
        ROL <16
        ROL <1
        ROL <3
        BCS _fsub
        LDA <1
        SEC
        SBC <10
        TAY
        LDA <3
        SBC <12
        BCC _dskip
        STA <3
        STY <1
        INC <14
        BRA _dskip
_fsub   LDA <1
        SEC
        SBC <10
        STA <1
        LDA <3
        SBC <12
        STA <3
        INC <14
_dskip  DEX
        BNE _dloop
_done   TSC
        CLC
        ADC #4
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
; Compact IRQ-safe form for -finline-const-mul=size|auto: same frame
; and ABI as the speed helper, without the power-of-two fast path.
; ABI => S   args 8 · SP +4 · callee cleans; caller removes nothing
;            result: 4 bytes on stack
~UMOD32C START
; In-place operands, as ~UDIV32: frame starts at <1 (address S belongs to
; the next push): remainder <1/<3, D = S, <11 b_lo, <13 b_hi, <15 a_lo,
; <17 a_hi.
        PHD
        TSC
        SEC
        SBC #4
        TCS
        TCD
        LDA <12             ; b_hi
        ORA <10             ; b_lo
        BNE _rt06
        LDA #$8001
        STA >~IOError
        STZ <14
        STZ <16
        BRA _exit           ; result already 0: skip the remainder copy
_rt06   STZ <1              ; rem_lo = 0
        STZ <3              ; rem_hi = 0
        LDA <12             ; 16-bit divisor fast path?
        BNE _full32
_np2    LDA <16             ; 16-bit dividend too?
        BNE _div32_16
        LDA #0
        LDX #16
_d16    ASL <14
        ROL A
        BCS _s16
        CMP <10
        BCC _n16
_s16    SBC <10
_n16    DEX
        BNE _d16
        STA <1
        BRA _done
_div32_16 LDA #0
        LDX #16
_d32h   ASL <16
        ROL A
        BCS _s32h
        CMP <10
        BCC _n32h
_s32h   SBC <10
_n32h   DEX
        BNE _d32h
        LDX #16
_d32l   ASL <14
        ROL A
        BCS _s32l
        CMP <10
        BCC _n32l
_s32l   SBC <10
_n32l   DEX
        BNE _d32l
        STA <1
        BRA _done
_full32 LDX #32
_dloop  ASL <14
        ROL <16
        ROL <1
        ROL <3
        BCS _fsub
        LDA <1
        SEC
        SBC <10
        TAY
        LDA <3
        SBC <12
        BCC _dskip
        STA <3
        STY <1
        BRA _dskip
_fsub   LDA <1
        SEC
        SBC <10
        STA <1
        LDA <3
        SBC <12
        STA <3
_dskip  DEX
        BNE _dloop
_done   LDA <1
        STA <14
        LDA <3
        STA <16
_exit   TSC
        CLC
        ADC #4
        TCS
        PLD
        SEP #$20
        LDA 3,S
        STA 7,S
        REP #$20
        LDA 1,S
        STA 5,S
        PLA
        PLA
        RTL
        ENDP
