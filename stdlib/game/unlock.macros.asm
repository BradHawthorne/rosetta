;-----------------------------------------------------------
; unlock.macros.asm - Unlock/Progression System
; Part of the Rosetta Standard Library
;
; Provides content unlocking:
; - Condition-based unlocks
; - Progress tracking
; - Multi-requirement unlocks
; - Unlock notifications
;-----------------------------------------------------------

;-----------------------------------------------------------
; UNLOCK DEFINITION STRUCTURE
;
;   +0: ID (word)
;   +2: Type (word)
;   +4: Requirement type (word)
;   +6: Requirement value (word)
;   +8: Progress current (word)
;  +10: Flags (word)
;-----------------------------------------------------------

ULOCK_ID        equ 0
ULOCK_TYPE      equ 2
ULOCK_REQTYPE   equ 4
ULOCK_REQVAL    equ 6
ULOCK_PROGRESS  equ 8
ULOCK_FLAGS     equ 10
ULOCK_SIZE      equ 12

; Unlock types (what is being unlocked)
UTYPE_CHARACTER equ 0
UTYPE_LEVEL     equ 1
UTYPE_ITEM      equ 2
UTYPE_MODE      equ 3
UTYPE_COSMETIC  equ 4
UTYPE_MUSIC     equ 5
UTYPE_ART       equ 6

; Requirement types
UREQ_SCORE      equ 0           ; Reach score
UREQ_KILLS      equ 1           ; Kill count
UREQ_COMPLETE   equ 2           ; Complete level count
UREQ_COLLECT    equ 3           ; Collect item count
UREQ_TIME       equ 4           ; Play time (minutes)
UREQ_PERFECT    equ 5           ; Perfect completions
UREQ_SECRET     equ 6           ; Find secrets
UREQ_COMBO      equ 7           ; Max combo reached

; Unlock flags
ULOCKF_AVAILABLE equ $0001      ; Unlock is possible
ULOCKF_UNLOCKED  equ $0002      ; Already unlocked
ULOCKF_HIDDEN    equ $0004      ; Hidden until unlocked
ULOCKF_NOTIFY    equ $0008      ; Show notification on unlock

;-----------------------------------------------------------
; UNLOCK MANAGER STRUCTURE
;
;   +0: Unlock array pointer (long)
;   +4: Unlock count (word)
;   +6: Unlocked callback (long)
;  +10: Last unlocked ID (word)
;-----------------------------------------------------------

UMGR_UNLOCKS    equ 0
UMGR_COUNT      equ 4
UMGR_CALLBACK   equ 6
UMGR_LASTID     equ 10
UMGR_SIZE       equ 12

;-----------------------------------------------------------
; _UnlockMgrInit - Initialize unlock manager
;
; INPUT:
;   &mgr = manager structure
;   &unlocks = unlock definitions array
;   &count = number of unlocks
;-----------------------------------------------------------
        MACRO
&lab    _UnlockMgrInit &mgr,&unlocks,&count
&lab    lda #<&unlocks
        sta &mgr+UMGR_UNLOCKS
        lda #>&unlocks
        sta &mgr+UMGR_UNLOCKS+2
        lda #&count
        sta &mgr+UMGR_COUNT
        stz &mgr+UMGR_CALLBACK
        stz &mgr+UMGR_CALLBACK+2
        lda #$FFFF
        sta &mgr+UMGR_LASTID
        MEND

;-----------------------------------------------------------
; _UnlockSetCallback - Set unlock notification callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback (A=unlock ID, X=type)
;-----------------------------------------------------------
        MACRO
&lab    _UnlockSetCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+UMGR_CALLBACK
        lda #>&callback
        sta &mgr+UMGR_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _UnlockCheckProgress - Check and update progress
;
; INPUT:
;   &mgr = manager structure
;   A = requirement type (UREQ_*)
;   X = current value
;
; Checks all unlocks of this requirement type and updates.
;-----------------------------------------------------------
        MACRO
&lab    _UnlockCheckProgress &mgr
&lab    sta @ucp_reqtype
        stx @ucp_val
        lda &mgr+UMGR_COUNT
        sta @ucp_cnt
        ldy #0
@ucp_loop
        sty @ucp_off
        ; Check if already unlocked
        tya
        clc
        adc #ULOCK_FLAGS
        tay
        lda [&mgr+UMGR_UNLOCKS],y
        and #ULOCKF_UNLOCKED
        bne @ucp_next           ; Already unlocked
        ; Check requirement type
        ldy @ucp_off
        tya
        clc
        adc #ULOCK_REQTYPE
        tay
        lda [&mgr+UMGR_UNLOCKS],y
        cmp @ucp_reqtype
        bne @ucp_next           ; Different type
        ; Update progress
        ldy @ucp_off
        tya
        clc
        adc #ULOCK_PROGRESS
        tay
        lda @ucp_val
        sta [&mgr+UMGR_UNLOCKS],y
        ; Check if meets requirement
        ldy @ucp_off
        tya
        clc
        adc #ULOCK_REQVAL
        tay
        lda [&mgr+UMGR_UNLOCKS],y
        cmp @ucp_val
        bcc @ucp_unlock         ; req < val, unlocked!
        beq @ucp_unlock
        bra @ucp_next
@ucp_unlock
        ; Unlock it!
        ldy @ucp_off
        tya
        clc
        adc #ULOCK_FLAGS
        tay
        lda [&mgr+UMGR_UNLOCKS],y
        ora #ULOCKF_UNLOCKED
        sta [&mgr+UMGR_UNLOCKS],y
        ; Get ID for callback
        ldy @ucp_off
        lda [&mgr+UMGR_UNLOCKS],y
        sta @ucp_id
        sta &mgr+UMGR_LASTID
        ; Get type
        iny
        iny
        lda [&mgr+UMGR_UNLOCKS],y
        sta @ucp_type
        ; Call callback
        lda &mgr+UMGR_CALLBACK+2
        ora &mgr+UMGR_CALLBACK
        beq @ucp_next
        ldx @ucp_type
        lda @ucp_id
        jsr @ucp_cb
        bra @ucp_next
@ucp_cb jml [&mgr+UMGR_CALLBACK]
@ucp_next
        ldy @ucp_off
        tya
        clc
        adc #ULOCK_SIZE
        tay
        dec @ucp_cnt
        beq @ucp_done
        jmp @ucp_loop
@ucp_done
        bra @ucp_exit
@ucp_reqtype ds 2
@ucp_val ds 2
@ucp_cnt ds 2
@ucp_off ds 2
@ucp_id ds 2
@ucp_type ds 2
@ucp_exit
        MEND

;-----------------------------------------------------------
; _UnlockIsUnlocked - Check if unlock is active
;
; INPUT:
;   &mgr = manager structure
;   A = unlock ID
;
; OUTPUT:
;   Z = clear if unlocked
;-----------------------------------------------------------
        MACRO
&lab    _UnlockIsUnlocked &mgr
&lab    sta @uiu_id
        lda &mgr+UMGR_COUNT
        sta @uiu_cnt
        ldy #0
@uiu_loop
        ; Check ID
        lda [&mgr+UMGR_UNLOCKS],y
        cmp @uiu_id
        bne @uiu_next
        ; Found - check flags
        tya
        clc
        adc #ULOCK_FLAGS
        tay
        lda [&mgr+UMGR_UNLOCKS],y
        and #ULOCKF_UNLOCKED
        bra @uiu_done
@uiu_next
        tya
        clc
        adc #ULOCK_SIZE
        tay
        dec @uiu_cnt
        bne @uiu_loop
        lda #0                  ; Not found = not unlocked
@uiu_done
        bra @uiu_exit
@uiu_id ds 2
@uiu_cnt ds 2
@uiu_exit
        MEND

;-----------------------------------------------------------
; _UnlockGetProgress - Get progress for an unlock
;
; INPUT:
;   &mgr = manager structure
;   A = unlock ID
;
; OUTPUT:
;   A = current progress
;   X = required value
;-----------------------------------------------------------
        MACRO
&lab    _UnlockGetProgress &mgr
&lab    sta @ugp_id
        lda &mgr+UMGR_COUNT
        sta @ugp_cnt
        ldy #0
@ugp_loop
        lda [&mgr+UMGR_UNLOCKS],y
        cmp @ugp_id
        bne @ugp_next
        ; Found
        sty @ugp_off
        tya
        clc
        adc #ULOCK_PROGRESS
        tay
        lda [&mgr+UMGR_UNLOCKS],y
        sta @ugp_prog
        ldy @ugp_off
        tya
        clc
        adc #ULOCK_REQVAL
        tay
        lda [&mgr+UMGR_UNLOCKS],y
        tax
        lda @ugp_prog
        bra @ugp_done
@ugp_next
        tya
        clc
        adc #ULOCK_SIZE
        tay
        dec @ugp_cnt
        bne @ugp_loop
        lda #0
        tax
@ugp_done
        bra @ugp_exit
@ugp_id  ds 2
@ugp_cnt ds 2
@ugp_off ds 2
@ugp_prog ds 2
@ugp_exit
        MEND

;-----------------------------------------------------------
; _UnlockCount - Count unlocked items
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = unlocked count
;   X = total count
;-----------------------------------------------------------
        MACRO
&lab    _UnlockCount &mgr
&lab    stz @uc_unlocked
        lda &mgr+UMGR_COUNT
        sta @uc_cnt
        sta @uc_total
        ldy #ULOCK_FLAGS
@uc_loop
        lda [&mgr+UMGR_UNLOCKS],y
        and #ULOCKF_UNLOCKED
        beq @uc_next
        inc @uc_unlocked
@uc_next
        tya
        clc
        adc #ULOCK_SIZE
        tay
        dec @uc_cnt
        bne @uc_loop
        ldx @uc_total
        lda @uc_unlocked
        bra @uc_exit
@uc_unlocked ds 2
@uc_cnt ds 2
@uc_total ds 2
@uc_exit
        MEND

;-----------------------------------------------------------
; _UnlockForceUnlock - Manually unlock something
;
; INPUT:
;   &mgr = manager structure
;   A = unlock ID
;-----------------------------------------------------------
        MACRO
&lab    _UnlockForceUnlock &mgr
&lab    sta @ufu_id
        lda &mgr+UMGR_COUNT
        sta @ufu_cnt
        ldy #0
@ufu_loop
        lda [&mgr+UMGR_UNLOCKS],y
        cmp @ufu_id
        bne @ufu_next
        ; Found - unlock it
        tya
        clc
        adc #ULOCK_FLAGS
        tay
        lda [&mgr+UMGR_UNLOCKS],y
        ora #ULOCKF_UNLOCKED
        sta [&mgr+UMGR_UNLOCKS],y
        bra @ufu_done
@ufu_next
        tya
        clc
        adc #ULOCK_SIZE
        tay
        dec @ufu_cnt
        bne @ufu_loop
@ufu_done
        bra @ufu_exit
@ufu_id ds 2
@ufu_cnt ds 2
@ufu_exit
        MEND

;-----------------------------------------------------------
; _UnlockReset - Reset all unlocks
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _UnlockReset &mgr
&lab    lda &mgr+UMGR_COUNT
        sta @ur_cnt
        ldy #0
@ur_loop
        sty @ur_off
        ; Reset progress
        tya
        clc
        adc #ULOCK_PROGRESS
        tay
        lda #0
        sta [&mgr+UMGR_UNLOCKS],y
        ; Clear unlocked flag
        ldy @ur_off
        tya
        clc
        adc #ULOCK_FLAGS
        tay
        lda [&mgr+UMGR_UNLOCKS],y
        and #$FFFF-ULOCKF_UNLOCKED
        sta [&mgr+UMGR_UNLOCKS],y
        ; Next
        ldy @ur_off
        tya
        clc
        adc #ULOCK_SIZE
        tay
        dec @ur_cnt
        bne @ur_loop
        bra @ur_exit
@ur_cnt ds 2
@ur_off ds 2
@ur_exit
        MEND


