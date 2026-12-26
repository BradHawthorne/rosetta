; exec_linked_main.s — main module for linkiigs extern-ref test
;
; Defines `start` (the program entry) which JSLs into `helper` —
; an externally-defined symbol resolved by linkiigs.  Pairs with
; exec_linked_helper.s, linked together by linkiigs to produce a
; single output OMF with EXTERN reference records.  Bridge test
; exercises the sim's extern_ref resolution path.

        LONGA   ON
        LONGI   ON

start   START
        IMPORT  helper       ; declare helper as external
        JSL     helper       ; external — defined in helper.s
        STA     $4000        ; deposit return value
        STP
        END
