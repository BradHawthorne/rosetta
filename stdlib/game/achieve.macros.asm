;-----------------------------------------------------------
; achieve.macros.asm - Achievement System
; Part of the Rosetta Standard Library
;
; Provides achievement/trophy tracking:
; - Achievement definitions with progress
; - Unlock conditions (count, threshold, flag)
; - Notification callbacks
; - Persistence support
;-----------------------------------------------------------

;-----------------------------------------------------------
; ACHIEVEMENT STRUCTURE
;
;   +0: Achievement ID (word)
;   +2: Type (word)
;   +4: Current progress (word)
;   +6: Target value (word)
;   +8: Flags (word)
;  +10: Unlock callback (long)
;-----------------------------------------------------------

ACH_ID          equ 0
ACH_TYPE        equ 2
ACH_PROGRESS    equ 4
ACH_TARGET      equ 6
ACH_FLAGS       equ 8
ACH_CALLBACK    equ 10
ACH_SIZE        equ 14

; Achievement types
ACHTYPE_COUNT   equ 0           ; Reach target count
ACHTYPE_BOOL    equ 1           ; Single condition (target=1)
ACHTYPE_HIDDEN  equ 2           ; Hidden until unlocked

; Achievement flags
ACHF_ACTIVE     equ $0001       ; Achievement is trackable
ACHF_UNLOCKED   equ $0002       ; Has been unlocked
ACHF_NOTIFIED   equ $0004       ; User has been notified
ACHF_SECRET     equ $0008       ; Hidden from list until unlocked

;-----------------------------------------------------------
; ACHIEVEMENT MANAGER STRUCTURE
;
;   +0: Achievement array pointer (long)
;   +4: Achievement count (word)
;   +6: Total unlocked (word)
;   +8: Notification callback (long)
;  +12: Pending notification ID (word, $FFFF=none)
;-----------------------------------------------------------

ACHMGR_DATA     equ 0
ACHMGR_COUNT    equ 4
ACHMGR_UNLOCKED equ 6
ACHMGR_NOTIFY   equ 8
ACHMGR_PENDING  equ 12
ACHMGR_SIZE     equ 14

;-----------------------------------------------------------
; _AchieveDefine - Define an achievement
;
; INPUT:
;   &ach = achievement structure
;   &id = unique ID
;   &type = achievement type
;   &target = target value to unlock
;-----------------------------------------------------------
        MACRO
&lab    _AchieveDefine &ach,&id,&type,&target
&lab    lda #&id
        sta &ach+ACH_ID
        lda #&type
        sta &ach+ACH_TYPE
        stz &ach+ACH_PROGRESS
        lda #&target
        sta &ach+ACH_TARGET
        lda #ACHF_ACTIVE
        sta &ach+ACH_FLAGS
        stz &ach+ACH_CALLBACK
        stz &ach+ACH_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _AchieveSetCallback - Set achievement unlock callback
;
; INPUT:
;   &ach = achievement structure
;   &callback = callback address
;-----------------------------------------------------------
        MACRO
&lab    _AchieveSetCallback &ach,&callback
&lab    lda #<&callback
        sta &ach+ACH_CALLBACK
        lda #>&callback
        sta &ach+ACH_CALLBACK+2
        MEND

;-----------------------------------------------------------
; _AchieveMgrInit - Initialize achievement manager
;
; INPUT:
;   &mgr = manager structure
;   &data = achievement array
;   &count = number of achievements
;-----------------------------------------------------------
        MACRO
&lab    _AchieveMgrInit &mgr,&data,&count
&lab    lda #<&data
        sta &mgr+ACHMGR_DATA
        lda #>&data
        sta &mgr+ACHMGR_DATA+2
        lda #&count
        sta &mgr+ACHMGR_COUNT
        stz &mgr+ACHMGR_UNLOCKED
        stz &mgr+ACHMGR_NOTIFY
        stz &mgr+ACHMGR_NOTIFY+2
        lda #$FFFF
        sta &mgr+ACHMGR_PENDING
        MEND

;-----------------------------------------------------------
; _AchieveSetNotifyCallback - Set global notification callback
;
; INPUT:
;   &mgr = manager structure
;   &callback = callback address (called with A=achievement ID)
;-----------------------------------------------------------
        MACRO
&lab    _AchieveSetNotifyCallback &mgr,&callback
&lab    lda #<&callback
        sta &mgr+ACHMGR_NOTIFY
        lda #>&callback
        sta &mgr+ACHMGR_NOTIFY+2
        MEND

;-----------------------------------------------------------
; _AchieveAddProgress - Add progress to achievement by ID
;
; INPUT:
;   &mgr = manager structure
;   A = achievement ID
;   X = amount to add
;
; OUTPUT:
;   A = 1 if just unlocked, 0 otherwise
;-----------------------------------------------------------
        MACRO
&lab    _AchieveAddProgress &mgr
&lab    sta @aap_id
        stx @aap_amt
        ; Find achievement
        stz @aap_idx
@aap_lp lda @aap_idx
        cmp &mgr+ACHMGR_COUNT
        bcs @aap_notfound
        ; Calculate offset
        asl a                   ; *2
        sta @aap_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @aap_t              ; *10
        adc @aap_t              ; *12
        adc @aap_t              ; *14 = ACH_SIZE
        tay
        ; Check ID
        lda [&mgr+ACHMGR_DATA],y
        cmp @aap_id
        beq @aap_found
        inc @aap_idx
        bra @aap_lp
@aap_found
        sty @aap_off
        ; Check if already unlocked
        tya
        clc
        adc #ACH_FLAGS
        tay
        lda [&mgr+ACHMGR_DATA],y
        and #ACHF_UNLOCKED
        bne @aap_already
        ; Check if active
        lda [&mgr+ACHMGR_DATA],y
        and #ACHF_ACTIVE
        beq @aap_notfound
        ; Add progress
        ldy @aap_off
        tya
        clc
        adc #ACH_PROGRESS
        tay
        lda [&mgr+ACHMGR_DATA],y
        clc
        adc @aap_amt
        sta [&mgr+ACHMGR_DATA],y
        sta @aap_prog
        ; Check against target
        ldy @aap_off
        tya
        clc
        adc #ACH_TARGET
        tay
        lda [&mgr+ACHMGR_DATA],y
        cmp @aap_prog
        bcs @aap_nounlock       ; target > progress
        ; Unlock!
        ldy @aap_off
        tya
        clc
        adc #ACH_FLAGS
        tay
        lda [&mgr+ACHMGR_DATA],y
        ora #ACHF_UNLOCKED
        sta [&mgr+ACHMGR_DATA],y
        ; Increment unlocked count
        inc &mgr+ACHMGR_UNLOCKED
        ; Set pending notification
        lda @aap_id
        sta &mgr+ACHMGR_PENDING
        lda #1
        bra @aap_done
@aap_already
@aap_nounlock
@aap_notfound
        lda #0
@aap_done
        bra @aap_exit
@aap_id ds 2
@aap_amt ds 2
@aap_idx ds 2
@aap_t  ds 2
@aap_off ds 2
@aap_prog ds 2
@aap_exit
        MEND

;-----------------------------------------------------------
; _AchieveUnlock - Directly unlock achievement by ID
;
; INPUT:
;   &mgr = manager structure
;   A = achievement ID
;-----------------------------------------------------------
        MACRO
&lab    _AchieveUnlock &mgr
&lab    ldx #1
        _AchieveAddProgress &mgr
        MEND

;-----------------------------------------------------------
; _AchieveIsUnlocked - Check if achievement is unlocked
;
; INPUT:
;   &mgr = manager structure
;   A = achievement ID
;
; OUTPUT:
;   A = 1 if unlocked, 0 otherwise
;-----------------------------------------------------------
        MACRO
&lab    _AchieveIsUnlocked &mgr
&lab    sta @aiu_id
        ; Find achievement
        stz @aiu_idx
@aiu_lp lda @aiu_idx
        cmp &mgr+ACHMGR_COUNT
        bcs @aiu_no
        ; Calculate offset
        asl a
        sta @aiu_t
        asl a
        asl a
        clc
        adc @aiu_t
        adc @aiu_t
        adc @aiu_t
        tay
        ; Check ID
        lda [&mgr+ACHMGR_DATA],y
        cmp @aiu_id
        beq @aiu_found
        inc @aiu_idx
        bra @aiu_lp
@aiu_found
        ; Check flags
        tya
        clc
        adc #ACH_FLAGS
        tay
        lda [&mgr+ACHMGR_DATA],y
        and #ACHF_UNLOCKED
        beq @aiu_no
        lda #1
        bra @aiu_done
@aiu_no lda #0
@aiu_done
        bra @aiu_exit
@aiu_id ds 2
@aiu_idx ds 2
@aiu_t  ds 2
@aiu_exit
        MEND

;-----------------------------------------------------------
; _AchieveGetProgress - Get achievement progress
;
; INPUT:
;   &mgr = manager structure
;   A = achievement ID
;
; OUTPUT:
;   A = current progress ($FFFF if not found)
;   X = target value
;-----------------------------------------------------------
        MACRO
&lab    _AchieveGetProgress &mgr
&lab    sta @agp_id
        ; Find achievement
        stz @agp_idx
@agp_lp lda @agp_idx
        cmp &mgr+ACHMGR_COUNT
        bcs @agp_no
        ; Calculate offset
        asl a
        sta @agp_t
        asl a
        asl a
        clc
        adc @agp_t
        adc @agp_t
        adc @agp_t
        tay
        ; Check ID
        lda [&mgr+ACHMGR_DATA],y
        cmp @agp_id
        beq @agp_found
        inc @agp_idx
        bra @agp_lp
@agp_found
        ; Get progress
        tya
        clc
        adc #ACH_PROGRESS
        tay
        lda [&mgr+ACHMGR_DATA],y
        sta @agp_prog
        ; Get target
        tya
        clc
        adc #ACH_TARGET-ACH_PROGRESS
        tay
        lda [&mgr+ACHMGR_DATA],y
        tax
        lda @agp_prog
        bra @agp_done
@agp_no lda #$FFFF
        ldx #0
@agp_done
        bra @agp_exit
@agp_id ds 2
@agp_idx ds 2
@agp_t  ds 2
@agp_prog ds 2
@agp_exit
        MEND

;-----------------------------------------------------------
; _AchieveMgrUpdate - Process pending notifications
;
; INPUT:
;   &mgr = manager structure
;
; Calls notification callback if pending achievement.
;-----------------------------------------------------------
        MACRO
&lab    _AchieveMgrUpdate &mgr
&lab    lda &mgr+ACHMGR_PENDING
        cmp #$FFFF
        beq @amu_done
        ; Have pending notification
        sta @amu_id
        ; Clear pending
        lda #$FFFF
        sta &mgr+ACHMGR_PENDING
        ; Call notification callback if set
        lda &mgr+ACHMGR_NOTIFY+2
        ora &mgr+ACHMGR_NOTIFY
        beq @amu_done
        lda @amu_id
        jsr @amu_call
        bra @amu_done
@amu_call
        jml [&mgr+ACHMGR_NOTIFY]
@amu_done
        bra @amu_exit
@amu_id ds 2
@amu_exit
        MEND

;-----------------------------------------------------------
; _AchieveGetUnlockedCount - Get number of unlocked achievements
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = number unlocked
;   X = total achievements
;-----------------------------------------------------------
        MACRO
&lab    _AchieveGetUnlockedCount &mgr
&lab    lda &mgr+ACHMGR_UNLOCKED
        ldx &mgr+ACHMGR_COUNT
        MEND

;-----------------------------------------------------------
; _AchieveReset - Reset all achievements
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _AchieveReset &mgr
&lab    stz @ar_idx
@ar_lp  lda @ar_idx
        cmp &mgr+ACHMGR_COUNT
        bcs @ar_done
        ; Calculate offset
        asl a
        sta @ar_t
        asl a
        asl a
        clc
        adc @ar_t
        adc @ar_t
        adc @ar_t
        tay
        ; Reset progress
        tya
        clc
        adc #ACH_PROGRESS
        tay
        lda #0
        sta [&mgr+ACHMGR_DATA],y
        ; Reset flags (keep ACTIVE/SECRET, clear UNLOCKED/NOTIFIED)
        tya
        clc
        adc #ACH_FLAGS-ACH_PROGRESS
        tay
        lda [&mgr+ACHMGR_DATA],y
        and #ACHF_ACTIVE+ACHF_SECRET
        sta [&mgr+ACHMGR_DATA],y
        inc @ar_idx
        bra @ar_lp
@ar_done
        stz &mgr+ACHMGR_UNLOCKED
        lda #$FFFF
        sta &mgr+ACHMGR_PENDING
        bra @ar_exit
@ar_idx ds 2
@ar_t   ds 2
@ar_exit
        MEND

;-----------------------------------------------------------
; _AchieveSetSecret - Mark achievement as secret/hidden
;
; INPUT:
;   &ach = achievement structure
;-----------------------------------------------------------
        MACRO
&lab    _AchieveSetSecret &ach
&lab    lda &ach+ACH_FLAGS
        ora #ACHF_SECRET
        sta &ach+ACH_FLAGS
        MEND


