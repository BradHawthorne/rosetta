; exec_linked_helper.s — helper module for linkiigs extern-ref test
;
; Defines `helper` (referenced from exec_linked_main.s).  Returns
; $CAFE in A.  Linked together with main.s to produce a single OMF
; that exercises linkiigs' extern-ref preservation and the sim
; bridge's resolution path.

        LONGA   ON
        LONGI   ON

helper  START
        EXPORT  helper       ; make helper visible to other modules
        LDA     #$CAFE
        RTL
        END
