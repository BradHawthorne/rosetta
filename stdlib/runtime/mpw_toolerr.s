; mpw_toolerr.s -- the error word of the last toolbox or GS/OS call (owned).
;
; Ledger R-mpw-libs.  MPW IIGS C and Pascal programs read `_toolErr` (Pascal
; `_ToolErr`; MPW folds case) after a toolbox or GS/OS call: FolderPriv
; `if(_toolErr)` after FSTSpecific, FindFileGS `If _ToolErr=0` after
; OpenResourceFile.  The ORCA/MPW interfaces generated from the fact base
; declare it (cciigs include/orca/Types.h `extern int _toolErr`, pciigs
; include/orca/Types.p `_toolErr: Integer`); MPW's CLib and PLib held its
; storage, and the owned libraries built from this file and rt.s do.
;
; Facts: Apple's FINDFILE (MPW PascalIIGS + PLib) stores the word after every
; tool call through a shared stub, `JSL $E10004 / STA >_ToolErr / RTL`
; (segment main at $2045).  Written fresh; no Apple code.

        MACHINE 65816
_toolErr DATA
        EXPORT _toolErr
        DC.W 0
        ENDP
        END
