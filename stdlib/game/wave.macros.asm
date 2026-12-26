;-----------------------------------------------------------
; wave.macros.asm - Wave/Round System for Arena Games
; Part of the Rosetta Standard Library
;
; Provides wave-based enemy spawning:
; - Wave definitions
; - Spawn timing
; - Boss waves
; - Intermission periods
;-----------------------------------------------------------

;-----------------------------------------------------------
; WAVE SPAWN ENTRY STRUCTURE
;
;   +0: Enemy type (word)
;   +2: Count (word)
;   +4: Delay (word, frames between spawns)
;   +6: Spawn point (word)
;-----------------------------------------------------------

WSPAWN_TYPE     equ 0
WSPAWN_COUNT    equ 2
WSPAWN_DELAY    equ 4
WSPAWN_POINT    equ 6
WSPAWN_SIZE     equ 8

;-----------------------------------------------------------
; WAVE DEFINITION STRUCTURE
;
;   +0: Wave number (word)
;   +2: Spawn entries pointer (long)
;   +6: Entry count (word)
;   +8: Pre-delay (word, frames before wave starts)
;  +10: Boss type (word, $FFFF=no boss)
;  +12: Bonus (word)
;  +14: Flags (word)
;-----------------------------------------------------------

WAVEDEF_NUM     equ 0
WAVEDEF_SPAWNS  equ 2
WAVEDEF_ENTCNT  equ 6
WAVEDEF_PREDLY  equ 8
WAVEDEF_BOSS    equ 10
WAVEDEF_BONUS   equ 12
WAVEDEF_FLAGS   equ 14
WAVEDEF_SIZE    equ 16

; Wave flags
WAVEF_BOSS      equ $0001       ; Is a boss wave
WAVEF_TIMED     equ $0002       ; Time limit
WAVEF_SURVIVAL  equ $0004       ; Survive, don't kill

;-----------------------------------------------------------
; WAVE MANAGER STRUCTURE
;
;   +0: Wave defs pointer (long)
;   +4: Total waves (word)
;   +6: Current wave (word)
;   +8: State (word)
;  +10: Timer (word)
;  +12: Current spawn entry (word)
;  +14: Spawn count remaining (word)
;  +16: Spawn timer (word)
;  +18: Enemies alive (word)
;  +20: Spawn callback (long)
;  +24: Wave complete callback (long)
;  +28: All complete callback (long)
;-----------------------------------------------------------

WMGR_DEFS       equ 0
WMGR_TOTAL      equ 4
WMGR_CURRENT    equ 6
WMGR_STATE      equ 8
WMGR_TIMER      equ 10
WMGR_SPAWNENT   equ 12
WMGR_SPAWNCNT   equ 14
WMGR_SPAWNTMR   equ 16
WMGR_ALIVE      equ 18
WMGR_SPAWNCB    equ 20
WMGR_WAVECB     equ 24
WMGR_ALLCB      equ 28
WMGR_SIZE       equ 32

; Wave states
WSTATE_IDLE     equ 0
WSTATE_PREDELAY equ 1
WSTATE_SPAWNING equ 2
WSTATE_WAITING  equ 3           ; Waiting for enemies to die
WSTATE_COMPLETE equ 4

;-----------------------------------------------------------
; _WaveMgrInit - Initialize wave manager
;
; INPUT:
;   &mgr = manager structure
;   &defs = wave definitions array
;   &count = total wave count
;-----------------------------------------------------------
        MACRO
&lab    _WaveMgrInit &mgr,&defs,&count
&lab    lda #<&defs
        sta &mgr+WMGR_DEFS
        lda #>&defs
        sta &mgr+WMGR_DEFS+2
        lda #&count
        sta &mgr+WMGR_TOTAL
        stz &mgr+WMGR_CURRENT
        lda #WSTATE_IDLE
        sta &mgr+WMGR_STATE
        stz &mgr+WMGR_TIMER
        stz &mgr+WMGR_SPAWNENT
        stz &mgr+WMGR_SPAWNCNT
        stz &mgr+WMGR_SPAWNTMR
        stz &mgr+WMGR_ALIVE
        stz &mgr+WMGR_SPAWNCB
        stz &mgr+WMGR_SPAWNCB+2
        stz &mgr+WMGR_WAVECB
        stz &mgr+WMGR_WAVECB+2
        stz &mgr+WMGR_ALLCB
        stz &mgr+WMGR_ALLCB+2
        MEND

;-----------------------------------------------------------
; _WaveSetCallbacks - Set wave callbacks
;
; INPUT:
;   &mgr = manager structure
;   &spawncb = spawn callback (A=type, X=spawn point)
;   &wavecb = wave complete callback (A=wave number)
;   &allcb = all waves complete callback
;-----------------------------------------------------------
        MACRO
&lab    _WaveSetCallbacks &mgr,&spawncb,&wavecb,&allcb
&lab    lda #<&spawncb
        sta &mgr+WMGR_SPAWNCB
        lda #>&spawncb
        sta &mgr+WMGR_SPAWNCB+2
        lda #<&wavecb
        sta &mgr+WMGR_WAVECB
        lda #>&wavecb
        sta &mgr+WMGR_WAVECB+2
        lda #<&allcb
        sta &mgr+WMGR_ALLCB
        lda #>&allcb
        sta &mgr+WMGR_ALLCB+2
        MEND

;-----------------------------------------------------------
; _WaveStart - Start wave system (begins wave 0)
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _WaveStart &mgr
&lab    stz &mgr+WMGR_CURRENT
        _WaveBeginCurrent &mgr
        MEND

;-----------------------------------------------------------
; _WaveBeginCurrent - Begin current wave
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _WaveBeginCurrent &mgr
&lab    ; Get wave definition offset
        lda &mgr+WMGR_CURRENT
        asl a                   ; *2
        sta @wbc_off
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @wbc_off            ; *10
        sta @wbc_off
        asl a                   ; *20 (but we need *16)
        sec
        sbc @wbc_off            ; *16 = WAVEDEF_SIZE (approx)
        ; Actually: offset = current * 16
        lda &mgr+WMGR_CURRENT
        asl a
        asl a
        asl a
        asl a
        tay
        ; Get pre-delay
        tya
        clc
        adc #WAVEDEF_PREDLY
        tay
        lda [&mgr+WMGR_DEFS],y
        sta &mgr+WMGR_TIMER
        beq @wbc_spawn          ; No delay, start spawning
        lda #WSTATE_PREDELAY
        sta &mgr+WMGR_STATE
        bra @wbc_done
@wbc_spawn
        ; Initialize spawning
        stz &mgr+WMGR_SPAWNENT
        ; Get first spawn entry count
        lda &mgr+WMGR_CURRENT
        asl a
        asl a
        asl a
        asl a
        adc #WAVEDEF_SPAWNS
        tay
        lda [&mgr+WMGR_DEFS],y
        sta @wbc_sptr
        iny
        iny
        lda [&mgr+WMGR_DEFS],y
        sta @wbc_sptr+2
        ; Get count from first entry
        ldy #WSPAWN_COUNT
        lda [@wbc_sptr],y
        sta &mgr+WMGR_SPAWNCNT
        ; Get delay
        ldy #WSPAWN_DELAY
        lda [@wbc_sptr],y
        sta &mgr+WMGR_SPAWNTMR
        lda #WSTATE_SPAWNING
        sta &mgr+WMGR_STATE
@wbc_done
        bra @wbc_exit
@wbc_off ds 2
@wbc_sptr ds 4
@wbc_exit
        MEND

;-----------------------------------------------------------
; _WaveUpdate - Update wave manager
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = state (WSTATE_*)
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _WaveUpdate &mgr
&lab    lda &mgr+WMGR_STATE
        cmp #WSTATE_PREDELAY
        beq @wu_predly
        cmp #WSTATE_SPAWNING
        beq @wu_spawn
        cmp #WSTATE_WAITING
        beq @wu_wait
        bra @wu_done
@wu_predly
        ; Count down pre-delay
        dec &mgr+WMGR_TIMER
        bne @wu_done
        ; Start spawning
        _WaveBeginCurrent &mgr
        bra @wu_done
@wu_spawn
        ; Decrement spawn timer
        dec &mgr+WMGR_SPAWNTMR
        bne @wu_done
        ; Time to spawn
        ; Get current wave spawn data
        lda &mgr+WMGR_CURRENT
        asl a
        asl a
        asl a
        asl a
        adc #WAVEDEF_SPAWNS
        tay
        lda [&mgr+WMGR_DEFS],y
        sta @wu_sptr
        iny
        iny
        lda [&mgr+WMGR_DEFS],y
        sta @wu_sptr+2
        ; Calculate spawn entry offset
        lda &mgr+WMGR_SPAWNENT
        asl a
        asl a
        asl a                   ; *8 = WSPAWN_SIZE
        tay
        ; Get type
        lda [@wu_sptr],y
        sta @wu_type
        ; Get spawn point
        iny
        iny
        iny
        iny
        iny
        iny
        lda [@wu_sptr],y
        sta @wu_point
        ; Call spawn callback
        lda &mgr+WMGR_SPAWNCB+2
        ora &mgr+WMGR_SPAWNCB
        beq @wu_spawned
        ldx @wu_point
        lda @wu_type
        jsr @wu_scb
        bra @wu_spawned
@wu_scb jml [&mgr+WMGR_SPAWNCB]
@wu_spawned
        inc &mgr+WMGR_ALIVE
        ; Decrement count
        dec &mgr+WMGR_SPAWNCNT
        bne @wu_resetdly
        ; Move to next spawn entry
        inc &mgr+WMGR_SPAWNENT
        ; Check if more entries
        lda &mgr+WMGR_CURRENT
        asl a
        asl a
        asl a
        asl a
        adc #WAVEDEF_ENTCNT
        tay
        lda [&mgr+WMGR_DEFS],y
        cmp &mgr+WMGR_SPAWNENT
        beq @wu_alldone         ; All spawned
        ; Load next entry
        lda &mgr+WMGR_SPAWNENT
        asl a
        asl a
        asl a
        adc #WSPAWN_COUNT
        tay
        lda [@wu_sptr],y
        sta &mgr+WMGR_SPAWNCNT
        iny
        iny
        lda [@wu_sptr],y
        sta &mgr+WMGR_SPAWNTMR
        bra @wu_done
@wu_alldone
        ; All enemies spawned, wait for deaths
        lda #WSTATE_WAITING
        sta &mgr+WMGR_STATE
        bra @wu_done
@wu_resetdly
        ; Reset delay timer
        lda &mgr+WMGR_SPAWNENT
        asl a
        asl a
        asl a
        adc #WSPAWN_DELAY
        tay
        lda [@wu_sptr],y
        sta &mgr+WMGR_SPAWNTMR
        bra @wu_done
@wu_wait
        ; Check if all enemies dead
        lda &mgr+WMGR_ALIVE
        bne @wu_done
        ; Wave complete!
        lda &mgr+WMGR_WAVECB+2
        ora &mgr+WMGR_WAVECB
        beq @wu_nextwave
        lda &mgr+WMGR_CURRENT
        jsr @wu_wcb
        bra @wu_nextwave
@wu_wcb jml [&mgr+WMGR_WAVECB]
@wu_nextwave
        ; Next wave
        inc &mgr+WMGR_CURRENT
        lda &mgr+WMGR_CURRENT
        cmp &mgr+WMGR_TOTAL
        bcs @wu_allcomp
        _WaveBeginCurrent &mgr
        bra @wu_done
@wu_allcomp
        lda #WSTATE_COMPLETE
        sta &mgr+WMGR_STATE
        ; Call all complete callback
        lda &mgr+WMGR_ALLCB+2
        ora &mgr+WMGR_ALLCB
        beq @wu_done
        jsr @wu_acb
        bra @wu_done
@wu_acb jml [&mgr+WMGR_ALLCB]
@wu_done
        lda &mgr+WMGR_STATE
        bra @wu_exit
@wu_sptr ds 4
@wu_type ds 2
@wu_point ds 2
@wu_exit
        MEND

;-----------------------------------------------------------
; _WaveEnemyDied - Notify that an enemy died
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _WaveEnemyDied &mgr
&lab    lda &mgr+WMGR_ALIVE
        beq @wed_done
        dec &mgr+WMGR_ALIVE
@wed_done
        MEND

;-----------------------------------------------------------
; _WaveGetCurrent - Get current wave number
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = current wave (0-based)
;-----------------------------------------------------------
        MACRO
&lab    _WaveGetCurrent &mgr
&lab    lda &mgr+WMGR_CURRENT
        MEND

;-----------------------------------------------------------
; _WaveGetAlive - Get enemies alive count
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = alive count
;-----------------------------------------------------------
        MACRO
&lab    _WaveGetAlive &mgr
&lab    lda &mgr+WMGR_ALIVE
        MEND

;-----------------------------------------------------------
; _WaveIsComplete - Check if all waves complete
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = set if all complete
;-----------------------------------------------------------
        MACRO
&lab    _WaveIsComplete &mgr
&lab    lda &mgr+WMGR_STATE
        cmp #WSTATE_COMPLETE
        MEND


