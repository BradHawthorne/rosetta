; exec_pciigs_wrapper.s — call-and-stop wrapper for pciigs fixtures
;
; Standalone .s assembled by asmiigs into its own .omf, linked with
; the pciigs output via linkiigs.  Uses IMPORT to declare `tiny` as
; an external symbol — the pciigs output now emits EXPORT for its
; PROCs (libcg cg_emit_proc_start) so the linker can resolve.

        LONGA   ON
        LONGI   ON

; Ledger LNK-07: this segment used to be named `main`, and pciigs emits a
; GLOBAL `main` for the Pascal program body too -- so the two objects both
; defined `main` and the link relied on first-wins.  A relink against the
; result would have bound `main` to whichever record came first.  Renamed so
; there is exactly one definition.
wrapmain START
        IMPORT  tiny
        JSL     tiny
        STP
        END
