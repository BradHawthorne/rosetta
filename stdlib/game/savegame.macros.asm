;-----------------------------------------------------------
; savegame.macros.asm - Save Game System Macros
; Part of the Rosetta Standard Library
;
; Provides macros for game state persistence:
; - Save/load game data to GS/OS files
; - Checksum validation
; - Slot-based save management
;-----------------------------------------------------------

;-----------------------------------------------------------
; SAVE SLOT STRUCTURE
;
;   +0: Magic number ($534156 'SAV')
;   +4: Version (word)
;   +6: Checksum (word)
;   +8: Save time (long, ticks or timestamp)
;  +12: Slot number (word)
;  +14: Data size (word)
;  +16: Game data starts here
;-----------------------------------------------------------

SAVE_MAGIC      equ 0
SAVE_VERSION    equ 4
SAVE_CHECKSUM   equ 6
SAVE_TIME       equ 8
SAVE_SLOT       equ 12
SAVE_DATASIZE   equ 14
SAVE_DATA       equ 16
SAVE_HEADERSIZE equ 16

; Magic number for validation
SAVE_MAGICVAL   equ $00564153   ; 'SAV\0' little-endian

;-----------------------------------------------------------
; SAVE SYSTEM STRUCTURE
;
;   +0: Save path prefix (32 bytes, GS/OS path)
;  +32: Base filename (16 bytes)
;  +48: Current slot (word)
;  +50: Max slots (word)
;  +52: Data buffer pointer (long)
;  +56: Data buffer size (word)
;  +58: Game version (word)
;  +60: Last error (word)
;-----------------------------------------------------------

SS_PATH         equ 0
SS_PATHLEN      equ 32
SS_FILENAME     equ 32
SS_FILENAMELEN  equ 16
SS_SLOT         equ 48
SS_MAXSLOTS     equ 50
SS_BUFFER       equ 52
SS_BUFSIZE      equ 56
SS_VERSION      equ 58
SS_ERROR        equ 60
SS_SIZE         equ 62

;-----------------------------------------------------------
; _SaveSystemInit - Initialize save system
;
; INPUT:
;   &sys = save system structure
;   &path = save path (e.g., "1/MyGame/Saves/")
;   &filename = base filename (e.g., "SAVE")
;   &buffer = data buffer pointer
;   &bufsize = buffer size
;   &version = game version number
;   &maxslots = maximum save slots
;-----------------------------------------------------------
        MACRO
&lab    _SaveSystemInit &sys,&path,&filename,&buffer,&bufsize,&version,&maxslots
&lab    ; Copy path
        ldx #0
@ssi_cp lda &path,x
        sta &sys+SS_PATH,x
        beq @ssi_pdn
        inx
        cpx #SS_PATHLEN-1
        bcc @ssi_cp
        lda #0
        sta &sys+SS_PATH,x
@ssi_pdn
        ; Copy filename
        ldx #0
@ssi_fn lda &filename,x
        sta &sys+SS_FILENAME,x
        beq @ssi_fdn
        inx
        cpx #SS_FILENAMELEN-1
        bcc @ssi_fn
        lda #0
        sta &sys+SS_FILENAME,x
@ssi_fdn
        stz &sys+SS_SLOT
        lda #&maxslots
        sta &sys+SS_MAXSLOTS
        lda #<&buffer
        sta &sys+SS_BUFFER
        lda #>&buffer
        sta &sys+SS_BUFFER+2
        lda #&bufsize
        sta &sys+SS_BUFSIZE
        lda #&version
        sta &sys+SS_VERSION
        stz &sys+SS_ERROR
        MEND

;-----------------------------------------------------------
; _SaveCalcChecksum - Calculate checksum of data
;
; INPUT:
;   &data = data pointer (DP)
;   &len = data length
;
; OUTPUT:
;   A = 16-bit checksum
;-----------------------------------------------------------
        MACRO
&lab    _SaveCalcChecksum &data,&len
&lab    lda #0
        sta @scc_sum
        ldy #0
@scc_lp cpy &len
        bcs @scc_done
        lda (&data),y
        clc
        adc @scc_sum
        ; Rotate for better distribution
        rol a
        sta @scc_sum
        iny
        bra @scc_lp
@scc_done
        lda @scc_sum
        bra @scc_exit
@scc_sum ds 2
@scc_exit
        MEND

;-----------------------------------------------------------
; _SavePrepare - Prepare save buffer with header
;
; INPUT:
;   &sys = save system structure
;   &slot = slot number
;   &datasize = size of game data
;
; Initializes the buffer header. Caller should copy
; game data to buffer+SAVE_DATA, then call _SaveWrite.
;-----------------------------------------------------------
        MACRO
&lab    _SavePrepare &sys,&slot,&datasize
&lab    ; Get buffer pointer
        lda &sys+SS_BUFFER
        sta @sp_buf
        lda &sys+SS_BUFFER+2
        sta @sp_buf+2
        ; Write magic
        ldy #SAVE_MAGIC
        lda #<SAVE_MAGICVAL
        sta (@sp_buf),y
        iny
        iny
        lda #>SAVE_MAGICVAL
        sta (@sp_buf),y
        ; Write version
        ldy #SAVE_VERSION
        lda &sys+SS_VERSION
        sta (@sp_buf),y
        ; Checksum will be calculated later
        ; Write time (get from Misc Tools)
        pha
        pha
        ldx #$2503              ; GetTick
        jsl $E10000
        pla
        ldy #SAVE_TIME
        sta (@sp_buf),y
        pla
        ldy #SAVE_TIME+2
        sta (@sp_buf),y
        ; Write slot
        ldy #SAVE_SLOT
        lda #&slot
        sta (@sp_buf),y
        ; Write data size
        ldy #SAVE_DATASIZE
        lda #&datasize
        sta (@sp_buf),y
        bra @sp_done
@sp_buf ds 4
@sp_done
        MEND

;-----------------------------------------------------------
; _SaveWrite - Write save to file
;
; INPUT:
;   &sys = save system structure
;   &slot = slot number
;
; OUTPUT:
;   C = set if error (check SS_ERROR for code)
;
; Buffer must be prepared with _SavePrepare and data.
;-----------------------------------------------------------
        MACRO
&lab    _SaveWrite &sys,&slot
&lab    ; First calculate and store checksum
        lda &sys+SS_BUFFER
        sta @sw_buf
        lda &sys+SS_BUFFER+2
        sta @sw_buf+2
        ; Get data size
        ldy #SAVE_DATASIZE
        lda (@sw_buf),y
        sta @sw_dsize
        ; Calculate checksum of data portion
        lda &sys+SS_BUFFER
        clc
        adc #SAVE_DATA
        sta @sw_dptr
        lda &sys+SS_BUFFER+2
        adc #0
        sta @sw_dptr+2
        _SaveCalcChecksum @sw_dptr,@sw_dsize
        ; Store checksum
        ldy #SAVE_CHECKSUM
        sta (@sw_buf),y
        ; Build filename: path + filename + slot + ".sav"
        jsr @sw_makename
        ; Total file size = header + data
        lda @sw_dsize
        clc
        adc #SAVE_HEADERSIZE
        sta @sw_fsize
        ; Create/open file
        jsl $E100A8
        dc.w $2001              ; Create
        dc.l @sw_crec
        bcc @sw_crok
        ; File might exist, try to open anyway
@sw_crok
        jsl $E100A8
        dc.w $2010              ; Open
        dc.l @sw_orec
        bcs @sw_err
        ; Write data
        lda @sw_oref
        sta @sw_wref
        lda &sys+SS_BUFFER
        sta @sw_wbuf
        lda &sys+SS_BUFFER+2
        sta @sw_wbuf+2
        jsl $E100A8
        dc.w $2013              ; Write
        dc.l @sw_wrec
        php
        ; Close file
        pha
        jsl $E100A8
        dc.w $2014              ; Close
        dc.l @sw_clrec
        pla
        plp
        bcs @sw_err
        clc
        bra @sw_done
@sw_err lda #1
        sta &sys+SS_ERROR
        sec
        bra @sw_done
@sw_makename
        ; Build path+filename+slot+".sav"
        ldx #0
        ldy #0
        ; Copy path
@sw_mn1 lda &sys+SS_PATH,x
        beq @sw_mn2
        sta @sw_name+2,y        ; +2 for length word
        inx
        iny
        cpy #60
        bcc @sw_mn1
@sw_mn2 ; Copy filename
        ldx #0
@sw_mn3 lda &sys+SS_FILENAME,x
        beq @sw_mn4
        sta @sw_name+2,y
        inx
        iny
        cpy #60
        bcc @sw_mn3
@sw_mn4 ; Add slot digit
        lda #&slot
        clc
        adc #'0'
        sta @sw_name+2,y
        iny
        ; Add ".SAV"
        lda #'.'
        sta @sw_name+2,y
        iny
        lda #'S'
        sta @sw_name+2,y
        iny
        lda #'A'
        sta @sw_name+2,y
        iny
        lda #'V'
        sta @sw_name+2,y
        iny
        ; Store length
        sty @sw_name
        rts
@sw_done
        bra @sw_exit
@sw_buf ds 4
@sw_dptr ds 4
@sw_dsize ds 2
@sw_fsize ds 2
@sw_name ds 64                  ; GS/OS pathname (length-prefixed)
        ; GS/OS parameter blocks
@sw_crec
        dc.w 7                  ; pCount
        dc.l @sw_name           ; pathname
        dc.w $00C3              ; access (read/write)
        dc.w $06                ; fileType (BIN)
        dc.l $0000              ; auxType
        dc.w $01                ; storageType
        dc.l 0                  ; eof
        dc.l 0                  ; resourceEOF
@sw_orec
        dc.w 3                  ; pCount
@sw_oref ds 2                   ; refNum (returned)
        dc.l @sw_name           ; pathname
        dc.w $0003              ; requestAccess (read/write)
@sw_wrec
        dc.w 4                  ; pCount
@sw_wref ds 2                   ; refNum
@sw_wbuf ds 4                   ; dataBuffer
        dc.l 0                  ; requestCount (set at runtime)
        ds 4                    ; transferCount
@sw_clrec
        dc.w 1                  ; pCount
        ds 2                    ; refNum (copied from @sw_oref)
@sw_exit
        MEND

;-----------------------------------------------------------
; _SaveLoad - Load save from file
;
; INPUT:
;   &sys = save system structure
;   &slot = slot number
;
; OUTPUT:
;   C = set if error
;   On success, buffer contains loaded data.
;-----------------------------------------------------------
        MACRO
&lab    _SaveLoad &sys,&slot
&lab    ; Build filename
        jsr @sl_makename
        ; Open file
        jsl $E100A8
        dc.w $2010              ; Open
        dc.l @sl_orec
        bcs @sl_err
        ; Read header first
        lda @sl_oref
        sta @sl_rref
        lda &sys+SS_BUFFER
        sta @sl_rbuf
        lda &sys+SS_BUFFER+2
        sta @sl_rbuf+2
        lda #SAVE_HEADERSIZE
        sta @sl_rreq
        stz @sl_rreq+2
        jsl $E100A8
        dc.w $2012              ; Read
        dc.l @sl_rrec
        bcs @sl_close
        ; Validate magic
        lda &sys+SS_BUFFER
        sta @sl_buf
        lda &sys+SS_BUFFER+2
        sta @sl_buf+2
        ldy #SAVE_MAGIC
        lda (@sl_buf),y
        cmp #<SAVE_MAGICVAL
        bne @sl_badmagic
        iny
        iny
        lda (@sl_buf),y
        cmp #>SAVE_MAGICVAL
        bne @sl_badmagic
        ; Validate version
        ldy #SAVE_VERSION
        lda (@sl_buf),y
        cmp &sys+SS_VERSION
        bne @sl_badver
        ; Read data
        ldy #SAVE_DATASIZE
        lda (@sl_buf),y
        sta @sl_dsize
        sta @sl_rreq
        stz @sl_rreq+2
        lda &sys+SS_BUFFER
        clc
        adc #SAVE_DATA
        sta @sl_rbuf
        lda &sys+SS_BUFFER+2
        adc #0
        sta @sl_rbuf+2
        jsl $E100A8
        dc.w $2012              ; Read
        dc.l @sl_rrec
        bcs @sl_close
        ; Validate checksum
        _SaveCalcChecksum @sl_rbuf,@sl_dsize
        ldy #SAVE_CHECKSUM
        cmp (@sl_buf),y
        bne @sl_badchk
        ; Success
        jsr @sl_close
        clc
        bra @sl_done
@sl_badmagic
@sl_badver
@sl_badchk
        lda #2
        sta &sys+SS_ERROR
@sl_close
        jsl $E100A8
        dc.w $2014              ; Close
        dc.l @sl_clrec
        bra @sl_err
@sl_err sec
@sl_done
        bra @sl_exit
@sl_makename
        ; Same as write, build path+filename+slot+".sav"
        ldx #0
        ldy #0
@sl_mn1 lda &sys+SS_PATH,x
        beq @sl_mn2
        sta @sl_name+2,y
        inx
        iny
        cpy #60
        bcc @sl_mn1
@sl_mn2 ldx #0
@sl_mn3 lda &sys+SS_FILENAME,x
        beq @sl_mn4
        sta @sl_name+2,y
        inx
        iny
        cpy #60
        bcc @sl_mn3
@sl_mn4 lda #&slot
        clc
        adc #'0'
        sta @sl_name+2,y
        iny
        lda #'.'
        sta @sl_name+2,y
        iny
        lda #'S'
        sta @sl_name+2,y
        iny
        lda #'A'
        sta @sl_name+2,y
        iny
        lda #'V'
        sta @sl_name+2,y
        iny
        sty @sl_name
        rts
@sl_buf ds 4
@sl_dsize ds 2
@sl_name ds 64
@sl_orec
        dc.w 3
@sl_oref ds 2
        dc.l @sl_name
        dc.w $0001              ; readEnable
@sl_rrec
        dc.w 4
@sl_rref ds 2
@sl_rbuf ds 4
@sl_rreq ds 4
        ds 4                    ; transferCount
@sl_clrec
        dc.w 1
        ds 2
@sl_exit
        MEND

;-----------------------------------------------------------
; _SaveExists - Check if save file exists
;
; INPUT:
;   &sys = save system structure
;   &slot = slot number
;
; OUTPUT:
;   Z = clear if file exists
;-----------------------------------------------------------
        MACRO
&lab    _SaveExists &sys,&slot
&lab    ; Build filename and try GetFileInfo
        jsr @se_makename
        jsl $E100A8
        dc.w $2006              ; GetFileInfo
        dc.l @se_girec
        bcs @se_no
        lda #1                  ; Exists
        bra @se_done
@se_no  lda #0                  ; Doesn't exist
@se_done
        bra @se_exit
@se_makename
        ldx #0
        ldy #0
@se_mn1 lda &sys+SS_PATH,x
        beq @se_mn2
        sta @se_name+2,y
        inx
        iny
        cpy #60
        bcc @se_mn1
@se_mn2 ldx #0
@se_mn3 lda &sys+SS_FILENAME,x
        beq @se_mn4
        sta @se_name+2,y
        inx
        iny
        cpy #60
        bcc @se_mn3
@se_mn4 lda #&slot
        clc
        adc #'0'
        sta @se_name+2,y
        iny
        lda #'.'
        sta @se_name+2,y
        iny
        lda #'S'
        sta @se_name+2,y
        iny
        lda #'A'
        sta @se_name+2,y
        iny
        lda #'V'
        sta @se_name+2,y
        iny
        sty @se_name
        rts
@se_name ds 64
@se_girec
        dc.w 2
        dc.l @se_name
        ds 2                    ; access
@se_exit
        MEND

;-----------------------------------------------------------
; _SaveDelete - Delete a save file
;
; INPUT:
;   &sys = save system structure
;   &slot = slot number
;
; OUTPUT:
;   C = set if error
;-----------------------------------------------------------
        MACRO
&lab    _SaveDelete &sys,&slot
&lab    jsr @sd_makename
        jsl $E100A8
        dc.w $2002              ; Destroy
        dc.l @sd_drec
        bra @sd_done
@sd_makename
        ldx #0
        ldy #0
@sd_mn1 lda &sys+SS_PATH,x
        beq @sd_mn2
        sta @sd_name+2,y
        inx
        iny
        cpy #60
        bcc @sd_mn1
@sd_mn2 ldx #0
@sd_mn3 lda &sys+SS_FILENAME,x
        beq @sd_mn4
        sta @sd_name+2,y
        inx
        iny
        cpy #60
        bcc @sd_mn3
@sd_mn4 lda #&slot
        clc
        adc #'0'
        sta @sd_name+2,y
        iny
        lda #'.'
        sta @sd_name+2,y
        iny
        lda #'S'
        sta @sd_name+2,y
        iny
        lda #'A'
        sta @sd_name+2,y
        iny
        lda #'V'
        sta @sd_name+2,y
        iny
        sty @sd_name
        rts
@sd_name ds 64
@sd_drec
        dc.w 1
        dc.l @sd_name
@sd_done
        MEND


