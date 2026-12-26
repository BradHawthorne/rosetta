; exec_jsl_sub.s — JSL within a single segment
;
; Main pushes two 16-bit params via PEA, JSLs to a local sub which
; reads them via stack-relative addressing, adds, and stores to
; $4000.  Tests that asmiigs emits a correct intra-segment JSL
; (the sub label resolves to a bank-local address and the OMF
; relocation resolves to sim's load address via lib65816_sim_load_omf).

        LONGA   ON
        LONGI   ON

main    START

        PEA     $0005           ; param a (high at SP+4 after JSL)
        PEA     $0003           ; param b (high at SP+2 after JSL)
        JSL     add2            ; call local sub
        PLX                     ; discard b
        PLX                     ; discard a
        STP

add2    ANOP
        LDA     $06,S           ; load a (above 3-byte retaddr + b on stack)
        CLC
        ADC     $04,S           ; add b
        STA     $4000           ; store result
        RTL

        END
