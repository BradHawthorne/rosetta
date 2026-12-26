;-----------------------------------------------------------
; config.macros.asm - Configuration/Settings System
; Part of the Rosetta Standard Library
;
; Provides game settings management:
; - Key-value configuration
; - Default values
; - Save/load settings
; - Type validation
;-----------------------------------------------------------

;-----------------------------------------------------------
; CONFIG ENTRY STRUCTURE
;
;   +0: Key ID (word)
;   +2: Value type (word)
;   +4: Current value (word)
;   +6: Default value (word)
;   +8: Min value (word)
;  +10: Max value (word)
;-----------------------------------------------------------

CFG_KEY         equ 0
CFG_TYPE        equ 2
CFG_VALUE       equ 4
CFG_DEFAULT     equ 6
CFG_MIN         equ 8
CFG_MAX         equ 10
CFG_SIZE        equ 12

; Value types
CFGTYPE_INT     equ 0           ; Integer value
CFGTYPE_BOOL    equ 1           ; Boolean (0/1)
CFGTYPE_ENUM    equ 2           ; Enumeration (min=0, max=count-1)

; Common config keys
CFGKEY_VOLUME   equ 1
CFGKEY_MUSIC    equ 2
CFGKEY_SFX      equ 3
CFGKEY_DIFF     equ 4           ; Difficulty
CFGKEY_SPEED    equ 5
CFGKEY_VIBRATE  equ 6
CFGKEY_LANG     equ 7

;-----------------------------------------------------------
; CONFIG MANAGER STRUCTURE
;
;   +0: Entry array pointer (long)
;   +4: Entry count (word)
;   +6: Changed flag (word)
;-----------------------------------------------------------

CFGMGR_DATA     equ 0
CFGMGR_COUNT    equ 4
CFGMGR_CHANGED  equ 6
CFGMGR_SIZE     equ 8

;-----------------------------------------------------------
; _ConfigDefine - Define a config entry
;
; INPUT:
;   &cfg = config entry structure
;   &key = key ID
;   &type = value type
;   &default = default value
;   &min = minimum value
;   &max = maximum value
;-----------------------------------------------------------
        MACRO
&lab    _ConfigDefine &cfg,&key,&type,&default,&min,&max
&lab    lda #&key
        sta &cfg+CFG_KEY
        lda #&type
        sta &cfg+CFG_TYPE
        lda #&default
        sta &cfg+CFG_VALUE
        sta &cfg+CFG_DEFAULT
        lda #&min
        sta &cfg+CFG_MIN
        lda #&max
        sta &cfg+CFG_MAX
        MEND

;-----------------------------------------------------------
; _ConfigMgrInit - Initialize config manager
;
; INPUT:
;   &mgr = manager structure
;   &data = config entry array
;   &count = number of entries
;-----------------------------------------------------------
        MACRO
&lab    _ConfigMgrInit &mgr,&data,&count
&lab    lda #<&data
        sta &mgr+CFGMGR_DATA
        lda #>&data
        sta &mgr+CFGMGR_DATA+2
        lda #&count
        sta &mgr+CFGMGR_COUNT
        stz &mgr+CFGMGR_CHANGED
        MEND

;-----------------------------------------------------------
; _ConfigGet - Get config value by key
;
; INPUT:
;   &mgr = manager structure
;   A = key ID
;
; OUTPUT:
;   A = value ($FFFF if key not found)
;-----------------------------------------------------------
        MACRO
&lab    _ConfigGet &mgr
&lab    sta @cg_key
        ; Search for key
        stz @cg_idx
@cg_lp  lda @cg_idx
        cmp &mgr+CFGMGR_COUNT
        bcs @cg_notfound
        ; Calculate offset
        asl a                   ; *2
        sta @cg_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @cg_t               ; *10
        adc @cg_t               ; *12 = CFG_SIZE
        tay
        ; Check key
        lda [&mgr+CFGMGR_DATA],y
        cmp @cg_key
        beq @cg_found
        inc @cg_idx
        bra @cg_lp
@cg_found
        ; Get value
        tya
        clc
        adc #CFG_VALUE
        tay
        lda [&mgr+CFGMGR_DATA],y
        bra @cg_done
@cg_notfound
        lda #$FFFF
@cg_done
        bra @cg_exit
@cg_key ds 2
@cg_idx ds 2
@cg_t   ds 2
@cg_exit
        MEND

;-----------------------------------------------------------
; _ConfigSet - Set config value by key
;
; INPUT:
;   &mgr = manager structure
;   A = key ID
;   X = new value
;
; OUTPUT:
;   C = set if key not found or value invalid
;-----------------------------------------------------------
        MACRO
&lab    _ConfigSet &mgr
&lab    sta @cs_key
        stx @cs_val
        ; Search for key
        stz @cs_idx
@cs_lp  lda @cs_idx
        cmp &mgr+CFGMGR_COUNT
        bcs @cs_notfound
        ; Calculate offset
        asl a
        sta @cs_t
        asl a
        asl a
        clc
        adc @cs_t
        adc @cs_t
        tay
        sty @cs_off
        ; Check key
        lda [&mgr+CFGMGR_DATA],y
        cmp @cs_key
        beq @cs_found
        inc @cs_idx
        bra @cs_lp
@cs_found
        ; Validate value
        ldy @cs_off
        tya
        clc
        adc #CFG_MIN
        tay
        lda [&mgr+CFGMGR_DATA],y
        cmp @cs_val
        beq @cs_minok
        bcc @cs_minok
        bra @cs_invalid         ; Below min
@cs_minok
        ldy @cs_off
        tya
        clc
        adc #CFG_MAX
        tay
        lda [&mgr+CFGMGR_DATA],y
        cmp @cs_val
        bcs @cs_maxok
        bra @cs_invalid         ; Above max
@cs_maxok
        ; Set value
        ldy @cs_off
        tya
        clc
        adc #CFG_VALUE
        tay
        lda @cs_val
        sta [&mgr+CFGMGR_DATA],y
        ; Mark as changed
        lda #1
        sta &mgr+CFGMGR_CHANGED
        clc
        bra @cs_done
@cs_notfound
@cs_invalid
        sec
@cs_done
        bra @cs_exit
@cs_key ds 2
@cs_val ds 2
@cs_idx ds 2
@cs_t   ds 2
@cs_off ds 2
@cs_exit
        MEND

;-----------------------------------------------------------
; _ConfigReset - Reset config to defaults
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ConfigReset &mgr
&lab    stz @cr_idx
@cr_lp  lda @cr_idx
        cmp &mgr+CFGMGR_COUNT
        bcs @cr_done
        ; Calculate offset
        asl a
        sta @cr_t
        asl a
        asl a
        clc
        adc @cr_t
        adc @cr_t
        tay
        ; Copy default to value
        tya
        clc
        adc #CFG_DEFAULT
        tay
        lda [&mgr+CFGMGR_DATA],y
        pha
        tya
        sec
        sbc #CFG_DEFAULT-CFG_VALUE
        tay
        pla
        sta [&mgr+CFGMGR_DATA],y
        inc @cr_idx
        bra @cr_lp
@cr_done
        lda #1
        sta &mgr+CFGMGR_CHANGED
        bra @cr_exit
@cr_idx ds 2
@cr_t   ds 2
@cr_exit
        MEND

;-----------------------------------------------------------
; _ConfigIsChanged - Check if config has changed
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if changed
;-----------------------------------------------------------
        MACRO
&lab    _ConfigIsChanged &mgr
&lab    lda &mgr+CFGMGR_CHANGED
        MEND

;-----------------------------------------------------------
; _ConfigClearChanged - Clear changed flag
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ConfigClearChanged &mgr
&lab    stz &mgr+CFGMGR_CHANGED
        MEND

;-----------------------------------------------------------
; _ConfigToggle - Toggle boolean config
;
; INPUT:
;   &mgr = manager structure
;   A = key ID
;-----------------------------------------------------------
        MACRO
&lab    _ConfigToggle &mgr
&lab    sta @ct_key
        ; Get current value
        _ConfigGet &mgr
        cmp #$FFFF
        beq @ct_done
        ; Toggle
        eor #1
        and #1
        tax
        lda @ct_key
        _ConfigSet &mgr
@ct_done
        bra @ct_exit
@ct_key ds 2
@ct_exit
        MEND

;-----------------------------------------------------------
; _ConfigIncrement - Increment config value
;
; INPUT:
;   &mgr = manager structure
;   A = key ID
;-----------------------------------------------------------
        MACRO
&lab    _ConfigIncrement &mgr
&lab    sta @ci_key
        _ConfigGet &mgr
        cmp #$FFFF
        beq @ci_done
        inc a
        tax
        lda @ci_key
        _ConfigSet &mgr
@ci_done
        bra @ci_exit
@ci_key ds 2
@ci_exit
        MEND

;-----------------------------------------------------------
; _ConfigDecrement - Decrement config value
;
; INPUT:
;   &mgr = manager structure
;   A = key ID
;-----------------------------------------------------------
        MACRO
&lab    _ConfigDecrement &mgr
&lab    sta @cd_key
        _ConfigGet &mgr
        cmp #$FFFF
        beq @cd_done
        dec a
        tax
        lda @cd_key
        _ConfigSet &mgr
@cd_done
        bra @cd_exit
@cd_key ds 2
@cd_exit
        MEND


