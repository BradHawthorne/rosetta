;-----------------------------------------------------------
; room.macros.asm - Room/Level Management System
; Part of the Rosetta Standard Library
;
; Provides room-based level management:
; - Room transitions
; - Exit/entrance definitions
; - Room-local entities
; - Persistent state (visited, cleared, etc.)
;-----------------------------------------------------------

;-----------------------------------------------------------
; ROOM DEFINITION STRUCTURE
;
;   +0: Tilemap pointer (long)
;   +4: Tilemap width
;   +6: Tilemap height
;   +8: Music ID (word)
;  +10: Palette ID (word)
;  +12: Entity list pointer (long)
;  +16: Entity count (word)
;  +18: Exit list pointer (long)
;  +22: Exit count (word)
;  +24: Script pointer (long, optional)
;  +28: Flags (word)
;-----------------------------------------------------------

ROOM_TILEMAP    equ 0
ROOM_WIDTH      equ 4
ROOM_HEIGHT     equ 6
ROOM_MUSIC      equ 8
ROOM_PALETTE    equ 10
ROOM_ENTITIES   equ 12
ROOM_ENTCOUNT   equ 16
ROOM_EXITS      equ 18
ROOM_EXITCOUNT  equ 22
ROOM_SCRIPT     equ 24
ROOM_FLAGS      equ 28
ROOM_SIZE       equ 30

; Room flags
ROOMF_VISITED   equ $0001       ; Player has entered
ROOMF_CLEARED   equ $0002       ; All enemies defeated
ROOMF_LOCKED    equ $0004       ; Cannot enter
ROOMF_DARK      equ $0008       ; Requires light source
ROOMF_WATER     equ $0010       ; Underwater
ROOMF_NORETURN  equ $0020       ; One-way room

;-----------------------------------------------------------
; EXIT DEFINITION STRUCTURE
;
;   +0: X position (tile or pixel)
;   +2: Y position
;   +4: Width
;   +6: Height
;   +8: Target room ID (word)
;  +10: Target X (spawn position)
;  +12: Target Y
;  +14: Direction (which way player faces)
;  +16: Flags
;-----------------------------------------------------------

EXIT_X          equ 0
EXIT_Y          equ 2
EXIT_W          equ 4
EXIT_H          equ 6
EXIT_TARGET     equ 8
EXIT_TARGETX    equ 10
EXIT_TARGETY    equ 12
EXIT_DIR        equ 14
EXIT_FLAGS      equ 16
EXIT_SIZE       equ 18

; Exit directions
DIR_UP          equ 0
DIR_DOWN        equ 1
DIR_LEFT        equ 2
DIR_RIGHT       equ 3

; Exit flags
EXITF_ACTIVE    equ $0001
EXITF_LOCKED    equ $0002
EXITF_HIDDEN    equ $0004
EXITF_ONEWAY    equ $0008

;-----------------------------------------------------------
; ROOM MANAGER STATE
;
;   +0: Current room ID
;   +2: Current room pointer (long)
;   +6: Previous room ID
;   +8: Room table pointer (long)
;  +12: Room count
;  +14: State flags
;  +16: Transition type
;  +18: Transition progress
;-----------------------------------------------------------

RMGR_CURRENT    equ 0
RMGR_CURPTR     equ 2
RMGR_PREVIOUS   equ 6
RMGR_TABLE      equ 8
RMGR_COUNT      equ 12
RMGR_FLAGS      equ 14
RMGR_TRANS      equ 16
RMGR_TRANSPROG  equ 18
RMGR_SIZE       equ 20

; Manager flags
RMGRF_LOADING   equ $0001
RMGRF_TRANS     equ $0002       ; In transition

; Transition types
TRANS_NONE      equ 0
TRANS_FADE      equ 1
TRANS_SCROLL    equ 2
TRANS_DOOR      equ 3

;-----------------------------------------------------------
; _RoomMgrInit - Initialize room manager
;
; INPUT:
;   &mgr = room manager structure
;   &table = room definition table pointer
;   &count = number of rooms
;-----------------------------------------------------------
        MACRO
&lab    _RoomMgrInit &mgr,&table,&count
&lab    lda #$FFFF
        sta &mgr+RMGR_CURRENT           ; No room yet
        stz &mgr+RMGR_CURPTR
        stz &mgr+RMGR_CURPTR+2
        stz &mgr+RMGR_PREVIOUS
        lda #<&table
        sta &mgr+RMGR_TABLE
        lda #>&table
        sta &mgr+RMGR_TABLE+2
        lda #&count
        sta &mgr+RMGR_COUNT
        stz &mgr+RMGR_FLAGS
        stz &mgr+RMGR_TRANS
        stz &mgr+RMGR_TRANSPROG
        MEND

;-----------------------------------------------------------
; _RoomLoad - Load a room by ID
;
; INPUT:
;   &mgr = room manager
;   A = room ID
;
; Sets up current room pointer. Does not handle transitions.
;-----------------------------------------------------------
        MACRO
&lab    _RoomLoad &mgr
&lab    sta @rl_id
        ; Validate room ID
        cmp &mgr+RMGR_COUNT
        bcs @rl_bad
        ; Save previous
        lda &mgr+RMGR_CURRENT
        sta &mgr+RMGR_PREVIOUS
        ; Set current
        lda @rl_id
        sta &mgr+RMGR_CURRENT
        ; Calculate room pointer: table + id * ROOM_SIZE
        lda @rl_id
        ; Multiply by ROOM_SIZE (30)
        asl a                   ; *2
        sta @rl_t
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @rl_t               ; *18
        adc @rl_t               ; *20
        adc @rl_t               ; *22
        adc @rl_t               ; *24
        adc @rl_t               ; *26
        adc @rl_t               ; *28
        adc @rl_t               ; *30
        ; Add to table base
        clc
        adc &mgr+RMGR_TABLE
        sta &mgr+RMGR_CURPTR
        lda &mgr+RMGR_TABLE+2
        adc #0
        sta &mgr+RMGR_CURPTR+2
        ; Mark as visited
        ldy #ROOM_FLAGS
        lda [&mgr+RMGR_CURPTR],y
        ora #ROOMF_VISITED
        sta [&mgr+RMGR_CURPTR],y
        bra @rl_done
@rl_bad ; Invalid room ID
@rl_done
        bra @rl_exit
@rl_id  ds 2
@rl_t   ds 2
@rl_exit
        MEND

;-----------------------------------------------------------
; _RoomTransition - Start room transition
;
; INPUT:
;   &mgr = room manager
;   A = target room ID
;   X = transition type
;-----------------------------------------------------------
        MACRO
&lab    _RoomTransition &mgr,&targetx,&targety
&lab    sta @rt_room
        stx @rt_type
        ; Set transition state
        lda &mgr+RMGR_FLAGS
        ora #RMGRF_TRANS
        sta &mgr+RMGR_FLAGS
        lda @rt_type
        sta &mgr+RMGR_TRANS
        stz &mgr+RMGR_TRANSPROG
        ; Store target position for use after load
        lda #&targetx
        sta @rt_tx
        lda #&targety
        sta @rt_ty
        bra @rt_exit
@rt_room ds 2
@rt_type ds 2
@rt_tx  ds 2
@rt_ty  ds 2
@rt_exit
        MEND

;-----------------------------------------------------------
; _RoomCheckExits - Check player against room exits
;
; INPUT:
;   &mgr = room manager
;   &px = player X
;   &py = player Y
;   &pw = player width
;   &ph = player height
;
; OUTPUT:
;   A = exit index hit, or $FFFF if none
;-----------------------------------------------------------
        MACRO
&lab    _RoomCheckExits &mgr,&px,&py,&pw,&ph
&lab    ; Get exit list from current room
        ldy #ROOM_EXITS
        lda [&mgr+RMGR_CURPTR],y
        sta @rce_list
        iny
        iny
        lda [&mgr+RMGR_CURPTR],y
        sta @rce_list+2
        ldy #ROOM_EXITCOUNT
        lda [&mgr+RMGR_CURPTR],y
        sta @rce_count
        ; Check each exit
        stz @rce_idx
        stz @rce_off
@rce_lp lda @rce_idx
        cmp @rce_count
        bcs @rce_none
        ; Check if exit is active
        ldy @rce_off
        iny
        iny
        iny
        iny
        iny
        iny
        iny
        iny
        iny
        iny
        iny
        iny
        iny
        iny
        iny
        iny                     ; Offset to EXIT_FLAGS
        lda [@rce_list],y
        and #EXITF_ACTIVE
        beq @rce_next
        lda [@rce_list],y
        and #EXITF_LOCKED
        bne @rce_next
        ; Get exit bounds
        ldy @rce_off
        lda [@rce_list],y       ; Exit X
        sta @rce_ex
        iny
        iny
        lda [@rce_list],y       ; Exit Y
        sta @rce_ey
        iny
        iny
        lda [@rce_list],y       ; Exit W
        sta @rce_ew
        iny
        iny
        lda [@rce_list],y       ; Exit H
        sta @rce_eh
        ; AABB collision check
        ; player right > exit left
        lda &px
        clc
        adc #&pw
        cmp @rce_ex
        bcc @rce_next
        ; exit right > player left
        lda @rce_ex
        clc
        adc @rce_ew
        cmp &px
        bcc @rce_next
        ; player bottom > exit top
        lda &py
        clc
        adc #&ph
        cmp @rce_ey
        bcc @rce_next
        ; exit bottom > player top
        lda @rce_ey
        clc
        adc @rce_eh
        cmp &py
        bcc @rce_next
        ; Hit!
        lda @rce_idx
        bra @rce_done
@rce_next
        ; Move to next exit
        lda @rce_off
        clc
        adc #EXIT_SIZE
        sta @rce_off
        inc @rce_idx
        bra @rce_lp
@rce_none
        lda #$FFFF
@rce_done
        bra @rce_exit
@rce_list ds 4
@rce_count ds 2
@rce_idx ds 2
@rce_off ds 2
@rce_ex ds 2
@rce_ey ds 2
@rce_ew ds 2
@rce_eh ds 2
@rce_exit
        MEND

;-----------------------------------------------------------
; _RoomGetExit - Get exit data by index
;
; INPUT:
;   &mgr = room manager
;   A = exit index
;
; OUTPUT:
;   &target = target room ID
;   &tx = target X
;   &ty = target Y
;-----------------------------------------------------------
        MACRO
&lab    _RoomGetExit &mgr,&target,&tx,&ty
&lab    ; Calculate offset
        sta @rge_idx
        lda @rge_idx
        asl a                   ; *2
        sta @rge_t
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        clc
        adc @rge_t              ; *18 = EXIT_SIZE
        sta @rge_off
        ; Get exit list
        ldy #ROOM_EXITS
        lda [&mgr+RMGR_CURPTR],y
        sta @rge_list
        iny
        iny
        lda [&mgr+RMGR_CURPTR],y
        sta @rge_list+2
        ; Get target room
        ldy @rge_off
        tya
        clc
        adc #EXIT_TARGET
        tay
        lda [@rge_list],y
        sta &target
        ; Get target position
        ldy @rge_off
        tya
        clc
        adc #EXIT_TARGETX
        tay
        lda [@rge_list],y
        sta &tx
        iny
        iny
        lda [@rge_list],y
        sta &ty
        bra @rge_exit
@rge_idx ds 2
@rge_t  ds 2
@rge_off ds 2
@rge_list ds 4
@rge_exit
        MEND

;-----------------------------------------------------------
; _RoomGetCurrent - Get current room ID
;
; INPUT:
;   &mgr = room manager
;
; OUTPUT:
;   A = current room ID
;-----------------------------------------------------------
        MACRO
&lab    _RoomGetCurrent &mgr
&lab    lda &mgr+RMGR_CURRENT
        MEND

;-----------------------------------------------------------
; _RoomGetPrevious - Get previous room ID
;
; INPUT:
;   &mgr = room manager
;
; OUTPUT:
;   A = previous room ID
;-----------------------------------------------------------
        MACRO
&lab    _RoomGetPrevious &mgr
&lab    lda &mgr+RMGR_PREVIOUS
        MEND

;-----------------------------------------------------------
; _RoomIsVisited - Check if room has been visited
;
; INPUT:
;   &mgr = room manager
;   A = room ID
;
; OUTPUT:
;   Z = clear if visited
;-----------------------------------------------------------
        MACRO
&lab    _RoomIsVisited &mgr
&lab    ; Would need to look up room and check flag
        ; Simplified: just check current room
        ldy #ROOM_FLAGS
        lda [&mgr+RMGR_CURPTR],y
        and #ROOMF_VISITED
        MEND

;-----------------------------------------------------------
; _RoomSetFlag - Set room flag
;
; INPUT:
;   &mgr = room manager
;   A = flag to set
;-----------------------------------------------------------
        MACRO
&lab    _RoomSetFlag &mgr
&lab    sta @rsf_flag
        ldy #ROOM_FLAGS
        lda [&mgr+RMGR_CURPTR],y
        ora @rsf_flag
        sta [&mgr+RMGR_CURPTR],y
        bra @rsf_exit
@rsf_flag ds 2
@rsf_exit
        MEND

;-----------------------------------------------------------
; _RoomClearFlag - Clear room flag
;
; INPUT:
;   &mgr = room manager
;   A = flag to clear
;-----------------------------------------------------------
        MACRO
&lab    _RoomClearFlag &mgr
&lab    sta @rcf_flag
        lda @rcf_flag
        eor #$FFFF
        sta @rcf_t
        ldy #ROOM_FLAGS
        lda [&mgr+RMGR_CURPTR],y
        and @rcf_t
        sta [&mgr+RMGR_CURPTR],y
        bra @rcf_exit
@rcf_flag ds 2
@rcf_t  ds 2
@rcf_exit
        MEND


