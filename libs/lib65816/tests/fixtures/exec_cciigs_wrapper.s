; exec_cciigs_wrapper.s — call-and-stop wrapper for cciigs fixtures
;
; Standalone .s assembled by asmiigs into its own .omf, linked with
; the cciigs output via linkiigs.  Uses IMPORT to declare `main` as
; an external symbol — cciigs output now emits EXPORT for its PROCs
; (libcg cg_emit_proc_start) so the linker can resolve.

        LONGA   ON
        LONGI   ON

start   START
        IMPORT  main
        JSL     main
        STP
        END
