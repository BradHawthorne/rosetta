; valid_ds_fill.s -- DS count,fill must emit the fill byte (Merlin-compatible).
; Bare DS n still zeros.
;
; Expected bin: AA AA AA AA 00 00 60
        ORG  $0800
buf     DS   4,$AA
more    DS   2
        RTS
