; resource_glue.s - C-callable IIgs Resource Manager glue for cciigs.
;
; The FIRST C-linkable toolbox glue in the toolchain. Each routine is reached by
; JSL from cciigs-compiled C (the C prototype name resolves to the EXPORTed
; segment of the same name) and bridges the two calling conventions:
;
;   cciigs C ABI (verified empirically):
;     - args pushed RIGHT-TO-LEFT, so the LEFTMOST arg is at 4,S (just above the
;       3-byte JSL return); a 4-byte (Long/Pointer) arg is [lo @ lower, hi @ +2];
;     - word result returned in A; 32-bit (Long/Handle/Pointer) in A=lo, X=hi;
;     - the CALLER cleans the args (we leave them on the stack -- only RTL).
;   Toolbox (Pascal/inline): PHA result space first, then args left-to-right
;     (Longs hi-word then lo-word), LDX #callword, JSL $E10000; the tool pops its
;     inputs and leaves the result in the reserved space.
;
; So each stub: read C args off the stack, re-push them in toolbox order, LDX the
; callword (== stdlib/toolbox/resource.macros.asm), JSL $E10000, pull the result
; into A (and X for 32-bit), RTL. Stack offsets below account for each PHA shift.
;
; Assemble with: asmiigs resource_glue.s -o resource_glue.omf

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

;-----------------------------------------------------------------------
; void ResourceStartUp(Word userID)        -- $021E
;-----------------------------------------------------------------------
ResourceStartUp START
        EXPORT ResourceStartUp
        LDA 4,S             ; userID (leftmost C arg)
        PHA                 ; toolbox input
        LDX #$021E
        JSL $E10000
        RTL
        ENDP

;-----------------------------------------------------------------------
; void ResourceShutDown(void)              -- $031E
;-----------------------------------------------------------------------
ResourceShutDown START
        EXPORT ResourceShutDown
        LDX #$031E
        JSL $E10000
        RTL
        ENDP

;-----------------------------------------------------------------------
; Word ResourceVersion(void)               -- $041E
;-----------------------------------------------------------------------
ResourceVersion START
        EXPORT ResourceVersion
        PHA                 ; result space (1 word)
        LDX #$041E
        JSL $E10000
        PLA                 ; version -> A
        RTL
        ENDP

;-----------------------------------------------------------------------
; void CloseResourceFile(Word fileID)      -- $0B1E
;-----------------------------------------------------------------------
CloseResourceFile START
        EXPORT CloseResourceFile
        LDA 4,S             ; fileID
        PHA
        LDX #$0B1E
        JSL $E10000
        RTL
        ENDP

;-----------------------------------------------------------------------
; Word OpenResourceFile(Word openAccess, Pointer mapPtr, Pointer fileName) -- $0A1E
;   C args @ entry: access@4, mapPtr lo@6/hi@8, fileName lo@10/hi@12
;-----------------------------------------------------------------------
OpenResourceFile START
        EXPORT OpenResourceFile
        PHA                 ; toolbox result space (fileID)
        LDA 6,S             ; openAccess
        PHA
        LDA 12,S            ; mapPtr hi
        PHA
        LDA 12,S            ; mapPtr lo
        PHA
        LDA 20,S            ; fileName hi
        PHA
        LDA 20,S            ; fileName lo
        PHA
        LDX #$0A1E
        JSL $E10000
        PLA                 ; fileID -> A
        RTL
        ENDP

;-----------------------------------------------------------------------
; Handle LoadResource(Word resType, LongWord resID)       -- $0E1E
;   C args @ entry: resType@4, resID lo@6/hi@8 ; returns Handle in A=lo,X=hi
;-----------------------------------------------------------------------
LoadResource START
        EXPORT LoadResource
        PHA                 ; result space hi
        PHA                 ; result space lo (Handle, 2 words)
        LDA 8,S             ; resType
        PHA
        LDA 14,S            ; resID hi
        PHA
        LDA 14,S            ; resID lo
        PHA
        LDX #$0E1E
        JSL $E10000
        PLA                 ; handle lo -> A
        PLX                 ; handle hi -> X
        RTL
        ENDP

;-----------------------------------------------------------------------
; LongWord GetResourceSize(Word resType, LongWord resID)  -- $1D1E
;-----------------------------------------------------------------------
GetResourceSize START
        EXPORT GetResourceSize
        PHA
        PHA                 ; result space (size, 2 words)
        LDA 8,S             ; resType
        PHA
        LDA 14,S            ; resID hi
        PHA
        LDA 14,S            ; resID lo
        PHA
        LDX #$1D1E
        JSL $E10000
        PLA                 ; size lo -> A
        PLX                 ; size hi -> X
        RTL
        ENDP

;-----------------------------------------------------------------------
; Handle RMLoadNamedResource(Word resType, StringPtr name) -- $2C1E
;   C args @ entry: resType@4, name lo@6/hi@8 ; returns Handle in A=lo,X=hi
;-----------------------------------------------------------------------
RMLoadNamedResource START
        EXPORT RMLoadNamedResource
        PHA
        PHA                 ; result space (Handle, 2 words)
        LDA 8,S             ; resType
        PHA
        LDA 14,S            ; name ptr hi
        PHA
        LDA 14,S            ; name ptr lo
        PHA
        LDX #$2C1E
        JSL $E10000
        PLA                 ; handle lo -> A
        PLX                 ; handle hi -> X
        RTL
        ENDP

        END
