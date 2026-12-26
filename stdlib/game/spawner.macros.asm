;-----------------------------------------------------------
; spawner.macros.asm - Entity Spawner System
; Part of the Rosetta Standard Library
;
; Provides entity spawning management:
; - Timed spawning
; - Wave-based spawning
; - Spawn points
; - Spawn limits
;-----------------------------------------------------------

;-----------------------------------------------------------
; SPAWN POINT STRUCTURE
;
;   +0: X position (word)
;   +2: Y position (word)
;   +4: Entity type (word)
;   +6: Spawn delay (frames)
;   +8: Spawn count (how many to spawn)
;  +10: Current timer (word)
;  +12: Spawned count (word)
;  +14: Flags (word)
;-----------------------------------------------------------

SPPT_X          equ 0
SPPT_Y          equ 2
SPPT_TYPE       equ 4
SPPT_DELAY      equ 6
SPPT_COUNT      equ 8
SPPT_TIMER      equ 10
SPPT_SPAWNED    equ 12
SPPT_FLAGS      equ 14
SPPT_SIZE       equ 16

; Spawn point flags
SPPTF_ACTIVE    equ $0001
SPPTF_REPEAT    equ $0002       ; Reset after count reached
SPPTF_RANDOM    equ $0004       ; Randomize delay
SPPTF_TRIGGERED equ $0008       ; Only spawn when triggered

;-----------------------------------------------------------
; WAVE SPAWNER STRUCTURE
;
;   +0: Wave data pointer (long)
;   +4: Current wave index (word)
;   +6: Wave count (word)
;   +8: Wave timer (word)
;  +10: Wave delay (word)
;  +12: Entities remaining (word)
;  +14: Flags (word)
;-----------------------------------------------------------

WAVE_DATA       equ 0
WAVE_INDEX      equ 4
WAVE_COUNT      equ 6
WAVE_TIMER      equ 8
WAVE_DELAY      equ 10
WAVE_REMAINING  equ 12
WAVE_FLAGS      equ 14
WAVE_SIZE       equ 16

; Wave flags
WAVEF_ACTIVE    equ $0001
WAVEF_WAITING   equ $0002       ; Waiting for wave clear
WAVEF_COMPLETE  equ $0004       ; All waves done
WAVEF_LOOP      equ $0008       ; Loop waves

;-----------------------------------------------------------
; WAVE DATA ENTRY
;
;   +0: Entity type (word)
;   +2: Spawn count (word)
;   +4: Spawn delay (frames between spawns)
;   +6: Wave delay (frames before next wave)
;-----------------------------------------------------------

WDATA_TYPE      equ 0
WDATA_COUNT     equ 2
WDATA_SPDELAY   equ 4
WDATA_WVDELAY   equ 6
WDATA_SIZE      equ 8

;-----------------------------------------------------------
; _SpawnPointInit - Initialize spawn point
;
; INPUT:
;   &pt = spawn point structure
;   &x, &y = position
;   &type = entity type to spawn
;   &delay = frames between spawns
;   &count = total to spawn (0 = infinite)
;-----------------------------------------------------------
        MACRO
&lab    _SpawnPointInit &pt,&x,&y,&type,&delay,&count
&lab    lda #&x
        sta &pt+SPPT_X
        lda #&y
        sta &pt+SPPT_Y
        lda #&type
        sta &pt+SPPT_TYPE
        lda #&delay
        sta &pt+SPPT_DELAY
        sta &pt+SPPT_TIMER
        lda #&count
        sta &pt+SPPT_COUNT
        stz &pt+SPPT_SPAWNED
        lda #SPPTF_ACTIVE
        sta &pt+SPPT_FLAGS
        MEND

;-----------------------------------------------------------
; _SpawnPointUpdate - Update spawn point
;
; INPUT:
;   &pt = spawn point structure
;   &callback = spawn callback (A=type, X=x, Y=y)
;
; Call per frame. Invokes callback when spawn occurs.
;-----------------------------------------------------------
        MACRO
&lab    _SpawnPointUpdate &pt,&callback
&lab    lda &pt+SPPT_FLAGS
        and #SPPTF_ACTIVE
        beq @spu_done
        ; Check if triggered mode
        lda &pt+SPPT_FLAGS
        and #SPPTF_TRIGGERED
        bne @spu_done           ; Wait for trigger
        ; Check spawn limit
        lda &pt+SPPT_COUNT
        beq @spu_timer          ; 0 = infinite
        lda &pt+SPPT_SPAWNED
        cmp &pt+SPPT_COUNT
        bcs @spu_limit
@spu_timer
        ; Decrement timer
        lda &pt+SPPT_TIMER
        beq @spu_spawn
        dec a
        sta &pt+SPPT_TIMER
        bra @spu_done
@spu_spawn
        ; Reset timer
        lda &pt+SPPT_DELAY
        sta &pt+SPPT_TIMER
        ; Add randomization if enabled
        ; (Would call random here)
        ; Increment spawned count
        inc &pt+SPPT_SPAWNED
        ; Call spawn callback
        lda &pt+SPPT_TYPE
        ldx &pt+SPPT_X
        ldy &pt+SPPT_Y
        jsr &callback
        bra @spu_done
@spu_limit
        ; Check repeat
        lda &pt+SPPT_FLAGS
        and #SPPTF_REPEAT
        beq @spu_stop
        ; Reset
        stz &pt+SPPT_SPAWNED
        bra @spu_done
@spu_stop
        ; Deactivate
        lda &pt+SPPT_FLAGS
        and #$FFFF-SPPTF_ACTIVE
        sta &pt+SPPT_FLAGS
@spu_done
        MEND

;-----------------------------------------------------------
; _SpawnPointTrigger - Trigger a spawn point
;
; INPUT:
;   &pt = spawn point structure
;-----------------------------------------------------------
        MACRO
&lab    _SpawnPointTrigger &pt
&lab    ; Clear triggered flag to allow spawning
        lda &pt+SPPT_FLAGS
        and #$FFFF-SPPTF_TRIGGERED
        sta &pt+SPPT_FLAGS
        ; Reset timer for immediate spawn
        stz &pt+SPPT_TIMER
        MEND

;-----------------------------------------------------------
; _WaveSpawnerInit - Initialize wave spawner
;
; INPUT:
;   &wave = wave spawner structure
;   &data = wave data array
;   &count = number of waves
;-----------------------------------------------------------
        MACRO
&lab    _WaveSpawnerInit &wave,&data,&count
&lab    lda #<&data
        sta &wave+WAVE_DATA
        lda #>&data
        sta &wave+WAVE_DATA+2
        stz &wave+WAVE_INDEX
        lda #&count
        sta &wave+WAVE_COUNT
        stz &wave+WAVE_TIMER
        stz &wave+WAVE_DELAY
        stz &wave+WAVE_REMAINING
        lda #WAVEF_ACTIVE
        sta &wave+WAVE_FLAGS
        MEND

;-----------------------------------------------------------
; _WaveSpawnerStart - Start wave spawning
;
; INPUT:
;   &wave = wave spawner structure
;-----------------------------------------------------------
        MACRO
&lab    _WaveSpawnerStart &wave
&lab    lda &wave+WAVE_FLAGS
        ora #WAVEF_ACTIVE
        and #$FFFF-WAVEF_COMPLETE
        sta &wave+WAVE_FLAGS
        stz &wave+WAVE_INDEX
        ; Load first wave
        ldy #WDATA_COUNT
        lda [&wave+WAVE_DATA],y
        sta &wave+WAVE_REMAINING
        ldy #WDATA_SPDELAY
        lda [&wave+WAVE_DATA],y
        sta &wave+WAVE_TIMER
        MEND

;-----------------------------------------------------------
; _WaveSpawnerUpdate - Update wave spawner
;
; INPUT:
;   &wave = wave spawner structure
;   &callback = spawn callback (A=type)
;
; OUTPUT:
;   A = wave status (0=active, 1=wave complete, 2=all complete)
;-----------------------------------------------------------
        MACRO
&lab    _WaveSpawnerUpdate &wave,&callback
&lab    lda &wave+WAVE_FLAGS
        and #WAVEF_ACTIVE
        beq @wsu_done
        lda &wave+WAVE_FLAGS
        and #WAVEF_COMPLETE
        bne @wsu_alldone
        ; Check if waiting for wave clear
        lda &wave+WAVE_FLAGS
        and #WAVEF_WAITING
        bne @wsu_waiting
        ; Check spawn timer
        lda &wave+WAVE_TIMER
        beq @wsu_spawn
        dec a
        sta &wave+WAVE_TIMER
        lda #0
        bra @wsu_done
@wsu_spawn
        ; Get current wave data offset
        lda &wave+WAVE_INDEX
        asl a
        asl a
        asl a                   ; *8 = WDATA_SIZE
        sta @wsu_off
        ; Get spawn delay for reset
        clc
        adc #WDATA_SPDELAY
        tay
        lda [&wave+WAVE_DATA],y
        sta &wave+WAVE_TIMER
        ; Get entity type
        ldy @wsu_off
        lda [&wave+WAVE_DATA],y
        ; Call spawn callback
        jsr &callback
        ; Decrement remaining
        dec &wave+WAVE_REMAINING
        bne @wsu_active
        ; Wave complete - start delay
        lda @wsu_off
        clc
        adc #WDATA_WVDELAY
        tay
        lda [&wave+WAVE_DATA],y
        sta &wave+WAVE_DELAY
        beq @wsu_nextwave       ; No delay
        lda &wave+WAVE_FLAGS
        ora #WAVEF_WAITING
        sta &wave+WAVE_FLAGS
        lda #1
        bra @wsu_done
@wsu_waiting
        ; Waiting for delay or external signal
        lda &wave+WAVE_DELAY
        beq @wsu_nextwave
        dec a
        sta &wave+WAVE_DELAY
        lda #1
        bra @wsu_done
@wsu_nextwave
        ; Move to next wave
        lda &wave+WAVE_FLAGS
        and #$FFFF-WAVEF_WAITING
        sta &wave+WAVE_FLAGS
        inc &wave+WAVE_INDEX
        lda &wave+WAVE_INDEX
        cmp &wave+WAVE_COUNT
        bcs @wsu_complete
        ; Load next wave
        asl a
        asl a
        asl a
        sta @wsu_off
        clc
        adc #WDATA_COUNT
        tay
        lda [&wave+WAVE_DATA],y
        sta &wave+WAVE_REMAINING
        lda @wsu_off
        clc
        adc #WDATA_SPDELAY
        tay
        lda [&wave+WAVE_DATA],y
        sta &wave+WAVE_TIMER
@wsu_active
        lda #0
        bra @wsu_done
@wsu_complete
        ; Check loop
        lda &wave+WAVE_FLAGS
        and #WAVEF_LOOP
        beq @wsu_alldone
        ; Loop back
        stz &wave+WAVE_INDEX
        _WaveSpawnerStart &wave
        lda #0
        bra @wsu_done
@wsu_alldone
        lda &wave+WAVE_FLAGS
        ora #WAVEF_COMPLETE
        sta &wave+WAVE_FLAGS
        lda #2
@wsu_done
        bra @wsu_exit
@wsu_off ds 2
@wsu_exit
        MEND

;-----------------------------------------------------------
; _WaveDefine - Define wave data entry
;
; INPUT:
;   &type = entity type
;   &count = spawn count
;   &spdelay = delay between spawns
;   &wvdelay = delay after wave
;-----------------------------------------------------------
        MACRO
&lab    _WaveDefine &type,&count,&spdelay,&wvdelay
&lab    dc.w &type
        dc.w &count
        dc.w &spdelay
        dc.w &wvdelay
        MEND

;-----------------------------------------------------------
; _WaveIsComplete - Check if all waves complete
;
; INPUT:
;   &wave = wave spawner structure
;
; OUTPUT:
;   Z = clear if complete
;-----------------------------------------------------------
        MACRO
&lab    _WaveIsComplete &wave
&lab    lda &wave+WAVE_FLAGS
        and #WAVEF_COMPLETE
        MEND

;-----------------------------------------------------------
; _WaveGetIndex - Get current wave index
;
; INPUT:
;   &wave = wave spawner structure
;
; OUTPUT:
;   A = wave index
;-----------------------------------------------------------
        MACRO
&lab    _WaveGetIndex &wave
&lab    lda &wave+WAVE_INDEX
        MEND


