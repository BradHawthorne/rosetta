; fmul_value.s — runtime VALUE-harness fixture for the -ffixed ~FMUL multiply.
;
; Driven by scripts/differential/fixed_value_harness.py (ctest: rt_fixed_fmul_value).
;
; Proves the audit-fixed 16.16 multiply (~FMUL in stdlib/runtime/rt_fixed.s)
; produces the CORRECT product on real 65816 silicon (our gssquared oracle), not
; merely that it assembles.  This is the runtime follow-up the source-level guard
; in stdlib/runtime/check_rt_fixed_transcendentals.cmake calls out ("proven
; correct out-of-band by exhaustive simulation; a runiigs value-harness is the
; follow-up test").
;
; It exercises the exact partial product the audit bug corrupted: the internal
; unsigned 16x16->32 multiply _umul16($0100,$0100).  Before the fix a 16-bit
; multiplicand (`ASL _ma` with `ADC #0`) dropped the high partial products, so
; that inner multiply returned 0 and any product whose 16-bit limbs overflowed
; came out wrong.
;
; Test value:  256.0  x  1/256  =  1.0     (16.16)
;   256.0   = raw $01000000  (hi=$0100, lo=$0000)
;   1/256   = raw $00000100  (hi=$0000, lo=$0100)  = 0.00390625
;   product = 1.0 = raw $00010000  (hi=$0001, lo=$0000)
;
; ~FMUL routes this through partial-product 2 (ah*bl = $0100*$0100 = $00010000),
; the precise operation the audit comment cites as "$0100*$0100 = 0" pre-fix.
;   FIXED  code -> stored result = $00010000  (byte at E11E02 == $01)
;   BROKEN code -> stored result = $00000000  (byte at E11E02 == $00)  <- assert FAILS
;
; NOTE on the literal "256.0 * 256.0": that product is 65536.0, which OVERFLOWS
; the signed 16.16 range and wraps to 0 in BOTH the broken and fixed code, so it
; cannot distinguish them.  256.0 x 1/256 = 1.0 surfaces the identical $0100*$0100
; inner multiply while staying in range and yielding a distinctive nonzero result.
;
; Result is stored (4 bytes, little-endian 16.16) at $E11E00 so the gssquared
; A2GSPU_ASSERT "peek:" primitive can read it observation-free (MMU::probe_peek).
;
; ABI (rt_fixed.s):  Stack: ret(3) b(10) a(10) -> ret(3) result(10)
;   Caller pushes a (10 bytes) first, then b (10 bytes), then JSL.
;   Only the low 4 bytes of each 10-byte slot are significant (16.16 value);
;   bytes 5-10 are zero padding.
;
; Loaded + entered at $7E0000 via A2GSPU_RUN_BIN (gssquared sets full_pc here and
; does NOT set DBR, so this fixture sets DBR = program bank itself).

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

_start  START
        IMPORT ~FMUL

; --- native mode, 16-bit registers, known stack, DBR = program bank ---------
        CLC
        XCE                     ; native 65816
        REP #$30                ; 16-bit A / X / Y
        PHK
        PLB                     ; DBR = program bank ($7E) so ~FMUL's absolute
                                ;   scratch (_al,_ah,...) resolves in its own bank
        LDA #$0000
        TCD                     ; DP = 0
        LDX #$01FF
        TXS                     ; clean bank-0 stack

; --- push a = 256.0 (raw $01000000): pad,pad,pad, a.hi=$0100, a.lo=$0000 -----
        PEA $0000               ; a padding (bytes 9-10)
        PEA $0000               ; a padding (bytes 7-8)
        PEA $0000               ; a padding (bytes 5-6)
        PEA $0100               ; a.hi  (integer part = 256)
        PEA $0000               ; a.lo  (fraction   = 0)

; --- push b = 1/256 (raw $00000100): pad,pad,pad, b.hi=$0000, b.lo=$0100 -----
        PEA $0000               ; b padding
        PEA $0000               ; b padding
        PEA $0000               ; b padding
        PEA $0000               ; b.hi  (integer part = 0)
        PEA $0100               ; b.lo  (fraction   = 0.00390625)

        JSL ~FMUL               ; result(10) replaces a; b removed

; --- pull the 10-byte result; store the significant low 4 bytes -------------
        PLA                     ; result.lo (fraction word)
        STA >$E11E00
        PLA                     ; result.hi (integer word)
        STA >$E11E02
        PLA                     ; discard padding word 1
        PLA                     ; discard padding word 2
        PLA                     ; discard padding word 3

; --- park the CPU so nothing else touches the result before the assert ------
_spin   BRA _spin
        ENDP

        END
