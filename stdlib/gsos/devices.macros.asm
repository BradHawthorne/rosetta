;-----------------------------------------------------------
; devices.macros.asm - GS/OS Device Manager Macros
; Part of the Rosetta Standard Library
;
; Provides macros for device enumeration, status, and I/O.
;-----------------------------------------------------------

;-----------------------------------------------------------
; GS/OS Device Call Numbers
;-----------------------------------------------------------

GSDControl      equ $202E       ; Device control
GSDStatus       equ $202D       ; Device status
GSDRead         equ $202F       ; Device read
GSDWrite        equ $2030       ; Device write
GSDInfo         equ $202C       ; Get device info

;-----------------------------------------------------------
; Device Characteristics Flags
;-----------------------------------------------------------

devCharBlock    equ $0001       ; Block device
devCharWrite    equ $0002       ; Writable
devCharRead     equ $0004       ; Readable
devCharFormat   equ $0010       ; Formattable
devCharEject    equ $0020       ; Ejectable
devCharPartit   equ $0040       ; Partitioned
devCharGeneric  equ $0080       ; Generic driver
devCharNet      equ $0100       ; Network device

;-----------------------------------------------------------
; Device Status Codes
;-----------------------------------------------------------

devStatCode     equ $0000       ; Get device status
devBlockSize    equ $0001       ; Get block size
devBlockCount   equ $0002       ; Get block count
devCharStatus   equ $0003       ; Get character status
devWaitStatus   equ $0004       ; Wait for status change

;-----------------------------------------------------------
; Device Control Codes
;-----------------------------------------------------------

devCtlReset     equ $0000       ; Reset device
devCtlFormat    equ $0001       ; Format device
devCtlEject     equ $0002       ; Eject media
devCtlSetParms  equ $0003       ; Set parameters
devCtlSetInt    equ $0004       ; Set interrupt
devCtlClrInt    equ $0005       ; Clear interrupt

;-----------------------------------------------------------
; _GSDInfo - Get device information
;
; INPUT:
;   &pblock - Pointer to DeviceInfoRec
;
; DeviceInfoRec:
;   +0: pCount (word) - set to 8
;   +2: devNum (word) - device number to query
;   +4: devName (ptr) - pointer to result name buffer
;   +8: characteristics (word) - returned device flags
;  +10: totalBlocks (long) - total blocks on device
;  +14: slotNum (word) - slot number
;  +16: unitNum (word) - unit number
;  +18: version (word) - driver version
;  +20: deviceID (word) - device ID
;-----------------------------------------------------------
        MACRO
&lab    _GSDInfo &pblock
&lab    jsl $E100A8
        dc.w $202C
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSDStatus - Get device status
;
; INPUT:
;   &pblock - Pointer to DeviceStatusRec
;
; DeviceStatusRec:
;   +0: pCount (word)
;   +2: devNum (word) - device number
;   +4: statusCode (word) - status type to get
;   +6: statusList (ptr) - pointer to result buffer
;  +10: requestCount (long) - buffer size
;  +14: transferCount (long) - bytes actually returned
;-----------------------------------------------------------
        MACRO
&lab    _GSDStatus &pblock
&lab    jsl $E100A8
        dc.w $202D
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSDControl - Send control command to device
;
; INPUT:
;   &pblock - Pointer to DeviceControlRec
;
; DeviceControlRec:
;   +0: pCount (word)
;   +2: devNum (word) - device number
;   +4: controlCode (word) - control command
;   +6: controlList (ptr) - pointer to command data
;  +10: requestCount (long) - data size
;  +14: transferCount (long) - bytes actually sent
;-----------------------------------------------------------
        MACRO
&lab    _GSDControl &pblock
&lab    jsl $E100A8
        dc.w $202E
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSDRead - Read from device (low-level)
;
; INPUT:
;   &pblock - Pointer to DeviceIORecord
;
; DeviceIORecord:
;   +0: pCount (word)
;   +2: devNum (word) - device number
;   +4: buffer (ptr) - data buffer pointer
;   +8: requestCount (long) - bytes to read
;  +12: startingBlock (long) - starting block (block devices)
;  +16: blockSize (word) - bytes per block
;  +18: transferCount (long) - bytes actually read
;-----------------------------------------------------------
        MACRO
&lab    _GSDRead &pblock
&lab    jsl $E100A8
        dc.w $202F
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSDWrite - Write to device (low-level)
;
; INPUT:
;   &pblock - Pointer to DeviceIORecord
;-----------------------------------------------------------
        MACRO
&lab    _GSDWrite &pblock
&lab    jsl $E100A8
        dc.w $2030
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSBeginSession - Begin GS/OS session
;
; Acquires exclusive access to GS/OS for multi-call sequences.
;-----------------------------------------------------------
        MACRO
&lab    _GSBeginSession
&lab    jsl $E100A8
        dc.w $201D
        dc.l 0
        MEND

;-----------------------------------------------------------
; _GSEndSession - End GS/OS session
;
; Releases exclusive GS/OS access.
;-----------------------------------------------------------
        MACRO
&lab    _GSEndSession
&lab    jsl $E100A8
        dc.w $201E
        dc.l 0
        MEND

;-----------------------------------------------------------
; _GSSessionStatus - Get session status
;
; OUTPUT:
;   A = session status (0=no session, 1=session active)
;-----------------------------------------------------------
        MACRO
&lab    _GSSessionStatus
&lab    pha                     ; Space for result
        jsl $E100A8
        dc.w $201F
        dc.l @gss_pb
        pla
        bra @gss_done
@gss_pb dc.w 1                  ; pCount
        ds 2                    ; status
@gss_done
        MEND

;-----------------------------------------------------------
; _GSNullCall - GS/OS null call (for testing)
;
; Returns immediately with no error. Useful for testing
; GS/OS availability.
;-----------------------------------------------------------
        MACRO
&lab    _GSNullCall
&lab    jsl $E100A8
        dc.w $200D
        dc.l 0
        MEND

;-----------------------------------------------------------
; CONVENIENCE MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _GetDeviceCount - Get number of devices
;
; OUTPUT:
;   A = number of online devices
;-----------------------------------------------------------
        MACRO
&lab    _GetDeviceCount
&lab    jsl $E100A8
        dc.w $202C
        dc.l @gdc_pb
        lda @gdc_cnt
        bra @gdc_done
@gdc_pb dc.w 1                  ; pCount
        dc.w 0                  ; devNum = 0 to get count
@gdc_cnt ds 2
@gdc_done
        MEND

;-----------------------------------------------------------
; _EjectDisk - Eject disk from drive
;
; INPUT:
;   A = device number
;-----------------------------------------------------------
        MACRO
&lab    _EjectDisk
&lab    sta @ed_devnum
        jsl $E100A8
        dc.w $202E
        dc.l @ed_pb
        bra @ed_done
@ed_pb  dc.w 2                  ; pCount
@ed_devnum
        ds 2                    ; devNum
        dc.w devCtlEject        ; controlCode
        dc.l 0                  ; controlList
@ed_done
        MEND

;-----------------------------------------------------------
; _FormatDisk - Format disk (CAUTION!)
;
; INPUT:
;   A = device number
;
; WARNING: This destroys all data on the device!
;-----------------------------------------------------------
        MACRO
&lab    _FormatDisk
&lab    sta @fd_devnum
        jsl $E100A8
        dc.w $202E
        dc.l @fd_pb
        bra @fd_done
@fd_pb  dc.w 2                  ; pCount
@fd_devnum
        ds 2                    ; devNum
        dc.w devCtlFormat       ; controlCode
        dc.l 0                  ; controlList
@fd_done
        MEND

;-----------------------------------------------------------
; _GetBlockCount - Get number of blocks on device
;
; INPUT:
;   A = device number
;
; OUTPUT:
;   X:A = block count (32-bit)
;-----------------------------------------------------------
        MACRO
&lab    _GetBlockCount
&lab    sta @gbc_devnum
        jsl $E100A8
        dc.w $202D
        dc.l @gbc_pb
        lda @gbc_result
        ldx @gbc_result+2
        bra @gbc_done
@gbc_pb dc.w 5                  ; pCount
@gbc_devnum
        ds 2                    ; devNum
        dc.w devBlockCount      ; statusCode
        dc.l @gbc_result        ; statusList
        dc.l 4                  ; requestCount
        ds 4                    ; transferCount
@gbc_result
        ds 4                    ; result buffer
@gbc_done
        MEND

;-----------------------------------------------------------
; _IsDeviceOnline - Check if device is online
;
; INPUT:
;   A = device number
;
; OUTPUT:
;   Z = clear if online, set if offline
;   A = 0 if offline, non-zero if online
;-----------------------------------------------------------
        MACRO
&lab    _IsDeviceOnline
&lab    sta @ido_devnum
        jsl $E100A8
        dc.w $202D
        dc.l @ido_pb
        bcs @ido_offline        ; Error = offline
        lda #1                  ; Online
        bra @ido_done
@ido_offline
        lda #0                  ; Offline
@ido_done
        ; fall through
@ido_pb dc.w 2                  ; pCount
@ido_devnum
        ds 2                    ; devNum
        dc.w devStatCode        ; statusCode = get status
        MEND


