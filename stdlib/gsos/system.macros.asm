;-----------------------------------------------------------
; system.macros.asm - GS/OS System Information Macros
; Part of the Rosetta Standard Library
;
; Provides macros for system identification, memory info,
; and GS/OS configuration.
;-----------------------------------------------------------

;-----------------------------------------------------------
; GS/OS System Call Numbers
;-----------------------------------------------------------

GSGetVersion    equ $202A       ; Get GS/OS version
GSGetSysPrefs   equ $200F       ; Get system preferences
GSSetSysPrefs   equ $200C       ; Set system preferences
GSGetRefNum     equ $2038       ; Get reference number info
GSGetRefInfo    equ $2039       ; Get file reference info
GSGetStdRefNum  equ $2037       ; Get standard ref nums
GSShutDown      equ $2003       ; Shutdown system
GSExpandPath    equ $200E       ; Expand pathname

;-----------------------------------------------------------
; System Preference Flags
;-----------------------------------------------------------

prefSlot        equ $00FF       ; Slot mask for startup slot
prefFormat      equ $1000       ; Disk format confirm
prefEjectDisk   equ $2000       ; Eject disk on quit
prefRamDisk     equ $4000       ; RAM disk enabled
prefBitMapScan  equ $8000       ; Scan for bad blocks

;-----------------------------------------------------------
; _GSGetVersion - Get GS/OS version
;
; OUTPUT:
;   A = GS/OS version (BCD: $0601 = 6.01)
;-----------------------------------------------------------
        MACRO
&lab    _GSGetVersion
&lab    jsl $E100A8
        dc.w $202A
        dc.l @ggv_pb
        lda @ggv_ver
        bra @ggv_done
@ggv_pb dc.w 1                  ; pCount
@ggv_ver ds 2                   ; version
@ggv_done
        MEND

;-----------------------------------------------------------
; _GSGetSysPrefs - Get system preferences
;
; OUTPUT:
;   A = system preference flags
;-----------------------------------------------------------
        MACRO
&lab    _GSGetSysPrefs
&lab    jsl $E100A8
        dc.w $200F
        dc.l @gsp_pb
        lda @gsp_prefs
        bra @gsp_done
@gsp_pb dc.w 1                  ; pCount
@gsp_prefs ds 2                 ; preferences
@gsp_done
        MEND

;-----------------------------------------------------------
; _GSSetSysPrefs - Set system preferences
;
; INPUT:
;   A = system preference flags
;-----------------------------------------------------------
        MACRO
&lab    _GSSetSysPrefs
&lab    sta @ssp_prefs
        jsl $E100A8
        dc.w $200C
        dc.l @ssp_pb
        bra @ssp_done
@ssp_pb dc.w 1                  ; pCount
@ssp_prefs ds 2                 ; preferences
@ssp_done
        MEND

;-----------------------------------------------------------
; _GSGetBootVol - Get boot volume name
;
; INPUT:
;   &buf = pointer to buffer for volume name (GSString255)
;
; The buffer should be at least 34 bytes (2-byte length + 32 chars)
;-----------------------------------------------------------
        MACRO
&lab    _GSGetBootVol &buf
&lab    lda #<&buf
        sta @gbv_buf
        lda #>&buf
        sta @gbv_buf+2
        ; Set buffer size
        lda #32
        sta &buf                ; Length prefix
        jsl $E100A8
        dc.w $2028
        dc.l @gbv_pb
        bra @gbv_done
@gbv_pb dc.w 2                  ; pCount
        dc.w 0                  ; dataBuffer (not used)
@gbv_buf ds 4                   ; devName pointer
@gbv_done
        MEND

;-----------------------------------------------------------
; _GSExpandPath - Expand pathname (resolve prefixes)
;
; INPUT:
;   &input = pointer to input path (GSString255)
;   &output = pointer to output buffer (GSString255)
;-----------------------------------------------------------
        MACRO
&lab    _GSExpandPath &input,&output
&lab    jsl $E100A8
        dc.w $200E
        dc.l @gep_pb
        bra @gep_done
@gep_pb dc.w 2                  ; pCount
        dc.l &input             ; inputPath
        dc.l &output            ; outputPath
@gep_done
        MEND

;-----------------------------------------------------------
; SYSTEM INFORMATION
;-----------------------------------------------------------

;-----------------------------------------------------------
; _GetROMVersion - Get the IIgs ROM version
;
; Calls the firmware ID routine ($FE1F) through Misc Tools
; FWEntry ($2403), as GS/OS's own GetROMVersion does: on a
; IIgs it returns the ROM version in Y.  (ROS-4: this macro
; read $FBB3, the Apple II identification byte -- $06 on
; every IIe, IIc and IIgs -- so it never told ROMs apart.
; Checked in GSSquared ROM 3: 3.)
;
; REQUIRES: 16-bit A and X/Y (longa/longi on); X is clobbered.
; OUTPUT:
;   A = ROM version: $00 ROM 00, $01 ROM 01, $03 ROM 3
;-----------------------------------------------------------
        MACRO
&lab    _GetROMVersion
&lab    pha                     ; FWEntry result: Y, X, A, P
        pha
        pha
        pha
        pea $0000               ; A in
        pea $0000               ; X in
        pea $0000               ; Y in
        pea $FE1F               ; ID routine (emulation-mode entry)
        ldx #$2403              ; FWEntry
        jsl $E10000
        pla                     ; Y out = ROM version
        plx                     ; X, A and P out: dropped
        plx
        plx
        and #$00FF
        MEND

;-----------------------------------------------------------
; _GetMachineID - Get machine identification
;
; OUTPUT:
;   A = machine ID
;
; Returns the byte at $FBC0 ($E0 on an enhanced IIe and a
; IIgs, $00 on a IIc); $FBB3 is the identification byte ($06).
;-----------------------------------------------------------
        MACRO
&lab    _GetMachineID
&lab    sep #$20
        lda >$FBC0              ; Machine ID
        rep #$20
        and #$FF
        MEND

;-----------------------------------------------------------
; _GetMemorySize - Get total memory size
;
; Uses Misc Tools GetRomResource to get memory info.
;
; OUTPUT:
;   A = total RAM in KB
;-----------------------------------------------------------
        MACRO
&lab    _GetMemorySize
&lab    pha                     ; Space for result
        pha
        ldx #$1103              ; TotalMem
        jsl $E10000
        pla                     ; Low word (bytes, need to / 1024)
        plx                     ; High word
        ; Divide by 1024 (shift right 10)
        stx @gms_hi
        lsr @gms_hi
        ror a
        lsr @gms_hi
        ror a
        ; Result now in A (KB)
        bra @gms_done
@gms_hi ds 2
@gms_done
        MEND

;-----------------------------------------------------------
; _GetFreeMemory - Get free memory size
;
; OUTPUT:
;   X:A = free memory in bytes (32-bit)
;-----------------------------------------------------------
        MACRO
&lab    _GetFreeMemory
&lab    pha                     ; Space for result
        pha
        ldx #$1B03              ; FreeMem
        jsl $E10000
        pla
        plx
        MEND

;-----------------------------------------------------------
; _GetOSType - Determine operating system type
;
; OUTPUT:
;   A = 0 (ProDOS 8), 1 (GS/OS), 2 (P16)
;
; Checks for GS/OS by attempting a null call.
;-----------------------------------------------------------
        MACRO
&lab    _GetOSType
&lab    ; Try GS/OS null call
        clc
        jsl $E100A8
        dc.w $200D              ; NullGS (was $2003, OSShutdown)
        dc.l 0
        bcs @got_p8             ; Error = not GS/OS
        lda #1                  ; GS/OS
        bra @got_done
@got_p8 lda #0                  ; ProDOS 8
@got_done
        MEND

;-----------------------------------------------------------
; _GetBatteryRAM - Read battery-backed RAM
;
; INPUT:
;   A = byte offset (0-255)
;
; OUTPUT:
;   A = byte value
;-----------------------------------------------------------
        MACRO
&lab    _GetBatteryRAM
&lab    sep #$20
        sta $C034               ; Battery RAM address
        lda $C033               ; Read data
        rep #$20
        and #$FF
        MEND

;-----------------------------------------------------------
; _SetBatteryRAM - Write battery-backed RAM
;
; INPUT:
;   A = byte offset (0-255) in high byte
;       byte value in low byte
;-----------------------------------------------------------
        MACRO
&lab    _SetBatteryRAM
&lab    sep #$20
        xba                     ; Get offset
        sta $C034               ; Battery RAM address
        xba                     ; Get value
        sta $C033               ; Write data
        rep #$20
        MEND

;-----------------------------------------------------------
; LANGUAGE/KEYBOARD
;-----------------------------------------------------------

;-----------------------------------------------------------
; SHUTDOWN
;-----------------------------------------------------------

;-----------------------------------------------------------
; _GSRestart - Restart the system
;-----------------------------------------------------------
        MACRO
&lab    _GSRestart
&lab    jsl $E100A8
        dc.w $2003
        dc.l @gsr_pb
        bra @gsr_done
@gsr_pb dc.w 1                  ; pCount
        dc.w $0001              ; shutdownFlag = restart
@gsr_done
        MEND

;-----------------------------------------------------------
; _GSPowerOff - Power off the system (if supported)
;-----------------------------------------------------------
        MACRO
&lab    _GSPowerOff
&lab    jsl $E100A8
        dc.w $2003
        dc.l @gpo_pb
        bra @gpo_done
@gpo_pb dc.w 1                  ; pCount
        dc.w $0002              ; shutdownFlag = power off
@gpo_done
        MEND


