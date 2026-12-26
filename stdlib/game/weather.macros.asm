;-----------------------------------------------------------
; weather.macros.asm - Weather Effects System
; Part of the Rosetta Standard Library
;
; Provides environmental effects:
; - Rain with splash particles
; - Snow with accumulation
; - Wind affecting particles
; - Lightning flashes
; - Fog/mist overlay
;-----------------------------------------------------------

;-----------------------------------------------------------
; WEATHER PARTICLE STRUCTURE
;
;   +0: X position (8.8 fixed) (word)
;   +2: Y position (8.8 fixed) (word)
;   +4: Velocity X (8.8 fixed) (word)
;   +6: Velocity Y (8.8 fixed) (word)
;   +8: Type (word)
;  +10: Life (word)
;-----------------------------------------------------------

WPART_X         equ 0
WPART_Y         equ 2
WPART_VX        equ 4
WPART_VY        equ 6
WPART_TYPE      equ 8
WPART_LIFE      equ 10
WPART_SIZE      equ 12

; Weather particle types
WTYPE_NONE      equ 0
WTYPE_RAIN      equ 1
WTYPE_SNOW      equ 2
WTYPE_LEAF      equ 3
WTYPE_ASH       equ 4
WTYPE_SPLASH    equ 5           ; Rain splash on ground

;-----------------------------------------------------------
; WEATHER MANAGER STRUCTURE
;
;   +0: Particle array pointer (long)
;   +4: Max particles (word)
;   +6: Active particles (word)
;   +8: Weather type (word)
;  +10: Intensity (word, 0-255)
;  +12: Wind X (8.8 fixed) (word)
;  +14: Wind Y (8.8 fixed) (word)
;  +16: Screen width (word)
;  +18: Screen height (word)
;  +20: Ground Y (word)
;  +22: Lightning timer (word)
;  +24: Lightning flash (word, brightness)
;  +26: Fog density (word, 0-255)
;  +28: Fog color (word)
;  +30: Spawn accumulator (word)
;-----------------------------------------------------------

WMGR_PARTS      equ 0
WMGR_MAX        equ 4
WMGR_ACTIVE     equ 6
WMGR_TYPE       equ 8
WMGR_INTENSITY  equ 10
WMGR_WINDX      equ 12
WMGR_WINDY      equ 14
WMGR_SCREENW    equ 16
WMGR_SCREENH    equ 18
WMGR_GROUNDY    equ 20
WMGR_LTNGTIMER  equ 22
WMGR_LTNGFLASH  equ 24
WMGR_FOGDENSITY equ 26
WMGR_FOGCOLOR   equ 28
WMGR_SPAWNACC   equ 30
WMGR_SIZE       equ 32

; Weather types
WEATHER_NONE    equ 0
WEATHER_RAIN    equ 1
WEATHER_SNOW    equ 2
WEATHER_STORM   equ 3           ; Rain + lightning
WEATHER_LEAVES  equ 4
WEATHER_ASH     equ 5

;-----------------------------------------------------------
; _WeatherMgrInit - Initialize weather manager
;
; INPUT:
;   &mgr = manager structure
;   &parts = particle array
;   &max = max particles
;   &screenw = screen width
;   &screenh = screen height
;-----------------------------------------------------------
        MACRO
&lab    _WeatherMgrInit &mgr,&parts,&max,&screenw,&screenh
&lab    lda #<&parts
        sta &mgr+WMGR_PARTS
        lda #>&parts
        sta &mgr+WMGR_PARTS+2
        lda #&max
        sta &mgr+WMGR_MAX
        stz &mgr+WMGR_ACTIVE
        lda #WEATHER_NONE
        sta &mgr+WMGR_TYPE
        stz &mgr+WMGR_INTENSITY
        stz &mgr+WMGR_WINDX
        stz &mgr+WMGR_WINDY
        lda #&screenw
        sta &mgr+WMGR_SCREENW
        lda #&screenh
        sta &mgr+WMGR_SCREENH
        sta &mgr+WMGR_GROUNDY   ; Default ground at bottom
        stz &mgr+WMGR_LTNGTIMER
        stz &mgr+WMGR_LTNGFLASH
        stz &mgr+WMGR_FOGDENSITY
        stz &mgr+WMGR_FOGCOLOR
        stz &mgr+WMGR_SPAWNACC
        ; Clear all particles
        ldy #0
        lda #&max
        sta @wmi_cnt
@wmi_lp lda @wmi_cnt
        beq @wmi_done
        lda #WTYPE_NONE
        ldy #WPART_TYPE
@wmi_st sta [&mgr+WMGR_PARTS],y
        tya
        clc
        adc #WPART_SIZE
        tay
        dec @wmi_cnt
        bra @wmi_lp
@wmi_done
        bra @wmi_exit
@wmi_cnt ds 2
@wmi_exit
        MEND

;-----------------------------------------------------------
; _WeatherSet - Set weather type and intensity
;
; INPUT:
;   &mgr = manager structure
;   A = weather type
;   X = intensity (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _WeatherSet &mgr
&lab    sta &mgr+WMGR_TYPE
        stx &mgr+WMGR_INTENSITY
        MEND

;-----------------------------------------------------------
; _WeatherSetWind - Set wind direction
;
; INPUT:
;   &mgr = manager structure
;   A = wind X (8.8 fixed, negative=left)
;   X = wind Y (8.8 fixed)
;-----------------------------------------------------------
        MACRO
&lab    _WeatherSetWind &mgr
&lab    sta &mgr+WMGR_WINDX
        stx &mgr+WMGR_WINDY
        MEND

;-----------------------------------------------------------
; _WeatherSetFog - Set fog parameters
;
; INPUT:
;   &mgr = manager structure
;   A = fog density (0-255)
;   X = fog color
;-----------------------------------------------------------
        MACRO
&lab    _WeatherSetFog &mgr
&lab    sta &mgr+WMGR_FOGDENSITY
        stx &mgr+WMGR_FOGCOLOR
        MEND

;-----------------------------------------------------------
; _WeatherSpawnParticle - Spawn a weather particle
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _WeatherSpawnParticle &mgr
&lab    ; Find free slot
        stz @wsp_idx
        stz @wsp_off
@wsp_lp lda @wsp_idx
        cmp &mgr+WMGR_MAX
        bcs @wsp_full
        ldy @wsp_off
        tya
        clc
        adc #WPART_TYPE
        tay
        lda [&mgr+WMGR_PARTS],y
        cmp #WTYPE_NONE
        beq @wsp_got
        inc @wsp_idx
        lda @wsp_off
        clc
        adc #WPART_SIZE
        sta @wsp_off
        bra @wsp_lp
@wsp_got
        ; Set position at top, random X
        ldy @wsp_off
        ; Random X (use spawn accumulator as pseudo-random)
        lda &mgr+WMGR_SPAWNACC
        asl a
        asl a
        adc &mgr+WMGR_SPAWNACC
        eor #$1234
        sta &mgr+WMGR_SPAWNACC
        ; Modulo screen width (simplified)
        and #$00FF
        xba                     ; Convert to 8.8
        sta [&mgr+WMGR_PARTS],y ; X
        ; Y = 0 (top of screen)
        iny
        iny
        lda #0
        sta [&mgr+WMGR_PARTS],y ; Y
        ; Set velocity based on type
        lda &mgr+WMGR_TYPE
        cmp #WEATHER_RAIN
        beq @wsp_rain
        cmp #WEATHER_STORM
        beq @wsp_rain
        cmp #WEATHER_SNOW
        beq @wsp_snow
        ; Default: gentle fall
        bra @wsp_snow
@wsp_rain
        ; Rain: fast vertical, slight wind
        iny
        iny
        lda &mgr+WMGR_WINDX
        sta [&mgr+WMGR_PARTS],y ; VX
        iny
        iny
        lda #$0400              ; 4.0 pixels/frame
        sta [&mgr+WMGR_PARTS],y ; VY
        bra @wsp_settype
@wsp_snow
        ; Snow: slow, drifting
        iny
        iny
        lda &mgr+WMGR_WINDX
        lsr a                   ; Half wind effect
        sta [&mgr+WMGR_PARTS],y ; VX
        iny
        iny
        lda #$0080              ; 0.5 pixels/frame
        sta [&mgr+WMGR_PARTS],y ; VY
@wsp_settype
        ; Set type
        ldy @wsp_off
        tya
        clc
        adc #WPART_TYPE
        tay
        lda &mgr+WMGR_TYPE
        cmp #WEATHER_STORM
        bne @wsp_nstorm
        lda #WTYPE_RAIN
@wsp_nstorm
        sta [&mgr+WMGR_PARTS],y
        ; Set life
        iny
        iny
        lda #300                ; Long life
        sta [&mgr+WMGR_PARTS],y
        inc &mgr+WMGR_ACTIVE
@wsp_full
        bra @wsp_exit
@wsp_idx ds 2
@wsp_off ds 2
@wsp_exit
        MEND

;-----------------------------------------------------------
; _WeatherUpdate - Update all weather effects
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _WeatherUpdate &mgr
&lab    ; Spawn new particles based on intensity
        lda &mgr+WMGR_INTENSITY
        beq @wu_upd
        lsr a
        lsr a
        lsr a                   ; /8
        sta @wu_spawn
@wu_splp
        lda @wu_spawn
        beq @wu_upd
        _WeatherSpawnParticle &mgr
        dec @wu_spawn
        bra @wu_splp
@wu_upd
        ; Update existing particles
        stz @wu_idx
        stz @wu_off
@wu_lp  lda @wu_idx
        cmp &mgr+WMGR_MAX
        bcs @wu_ltng
        ; Check if active
        ldy @wu_off
        tya
        clc
        adc #WPART_TYPE
        tay
        lda [&mgr+WMGR_PARTS],y
        cmp #WTYPE_NONE
        beq @wu_next
        ; Update position
        ; X += VX
        ldy @wu_off
        lda [&mgr+WMGR_PARTS],y ; X
        sta @wu_x
        tya
        clc
        adc #WPART_VX
        tay
        lda [&mgr+WMGR_PARTS],y ; VX
        clc
        adc @wu_x
        ldy @wu_off
        sta [&mgr+WMGR_PARTS],y ; X
        ; Y += VY
        iny
        iny
        lda [&mgr+WMGR_PARTS],y ; Y
        sta @wu_y
        tya
        clc
        adc #WPART_VY-WPART_Y
        tay
        lda [&mgr+WMGR_PARTS],y ; VY
        clc
        adc @wu_y
        tya
        sec
        sbc #WPART_VY-WPART_Y
        tay
        sta [&mgr+WMGR_PARTS],y ; Y
        sta @wu_y
        ; Check if below ground
        lda @wu_y
        xba                     ; Get integer part
        and #$00FF
        cmp &mgr+WMGR_GROUNDY
        bcc @wu_next
        ; Hit ground - remove particle
        ldy @wu_off
        tya
        clc
        adc #WPART_TYPE
        tay
        lda #WTYPE_NONE
        sta [&mgr+WMGR_PARTS],y
        dec &mgr+WMGR_ACTIVE
@wu_next
        inc @wu_idx
        lda @wu_off
        clc
        adc #WPART_SIZE
        sta @wu_off
        bra @wu_lp
@wu_ltng
        ; Handle lightning (for storm)
        lda &mgr+WMGR_TYPE
        cmp #WEATHER_STORM
        bne @wu_fog
        ; Random lightning
        lda &mgr+WMGR_LTNGTIMER
        beq @wu_chkltng
        dec a
        sta &mgr+WMGR_LTNGTIMER
        ; Fade flash
        lda &mgr+WMGR_LTNGFLASH
        beq @wu_fog
        sec
        sbc #32
        bcs @wu_flok
        lda #0
@wu_flok
        sta &mgr+WMGR_LTNGFLASH
        bra @wu_fog
@wu_chkltng
        ; Random chance for lightning
        lda &mgr+WMGR_SPAWNACC
        and #$00FF
        cmp #250                ; ~2% chance per frame
        bcc @wu_fog
        ; Trigger lightning
        lda #$FF
        sta &mgr+WMGR_LTNGFLASH
        lda #60                 ; Cooldown
        sta &mgr+WMGR_LTNGTIMER
@wu_fog
        bra @wu_done
@wu_done
        bra @wu_exit
@wu_idx ds 2
@wu_off ds 2
@wu_x   ds 2
@wu_y   ds 2
@wu_spawn ds 2
@wu_exit
        MEND

;-----------------------------------------------------------
; _WeatherGetLightning - Get lightning flash intensity
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = flash intensity (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _WeatherGetLightning &mgr
&lab    lda &mgr+WMGR_LTNGFLASH
        MEND

;-----------------------------------------------------------
; _WeatherGetParticle - Get particle data for rendering
;
; INPUT:
;   &mgr = manager structure
;   A = particle index
;
; OUTPUT:
;   A = X position (pixels, $FFFF if inactive)
;   X = Y position (pixels)
;   Y = type
;-----------------------------------------------------------
        MACRO
&lab    _WeatherGetParticle &mgr
&lab    sta @wgp_idx
        ; Calculate offset
        asl a                   ; *2
        sta @wgp_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @wgp_t              ; *10
        adc @wgp_t              ; *12 = WPART_SIZE
        tay
        sty @wgp_off
        ; Check if active
        tya
        clc
        adc #WPART_TYPE
        tay
        lda [&mgr+WMGR_PARTS],y
        cmp #WTYPE_NONE
        beq @wgp_no
        sta @wgp_type
        ; Get X
        ldy @wgp_off
        lda [&mgr+WMGR_PARTS],y
        xba
        and #$00FF
        sta @wgp_x
        ; Get Y
        iny
        iny
        lda [&mgr+WMGR_PARTS],y
        xba
        and #$00FF
        tax
        ldy @wgp_type
        lda @wgp_x
        bra @wgp_done
@wgp_no lda #$FFFF
        ldx #$FFFF
        ldy #0
@wgp_done
        bra @wgp_exit
@wgp_idx ds 2
@wgp_off ds 2
@wgp_t  ds 2
@wgp_x  ds 2
@wgp_type ds 2
@wgp_exit
        MEND

;-----------------------------------------------------------
; _WeatherClear - Clear all particles
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _WeatherClear &mgr
&lab    stz @wc_idx
        stz @wc_off
@wc_lp  lda @wc_idx
        cmp &mgr+WMGR_MAX
        bcs @wc_done
        ldy @wc_off
        tya
        clc
        adc #WPART_TYPE
        tay
        lda #WTYPE_NONE
        sta [&mgr+WMGR_PARTS],y
        inc @wc_idx
        lda @wc_off
        clc
        adc #WPART_SIZE
        sta @wc_off
        bra @wc_lp
@wc_done
        stz &mgr+WMGR_ACTIVE
        bra @wc_exit
@wc_idx ds 2
@wc_off ds 2
@wc_exit
        MEND


