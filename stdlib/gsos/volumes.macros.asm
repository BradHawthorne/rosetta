;-----------------------------------------------------------
; volumes.macros.asm - GS/OS Volume Management Macros
; Part of the Rosetta Standard Library
;
; Provides volume operations:
; - Volume information queries
; - Volume enumeration
; - Mount/unmount operations
; - Free space calculation
;-----------------------------------------------------------

;-----------------------------------------------------------
; GS/OS Volume Call Numbers
;-----------------------------------------------------------

GSFormat        equ $2024       ; Format volume
GSEraseDisk     equ $2025       ; Erase disk
GSGetDevNum     equ $2020       ; Get device number
; GSDInfo, GSDStatus, GSDControl: defined once, in devices.macros.asm (ROS-4: including both
; files redefined them -- an assembler warning in every such program)

;-----------------------------------------------------------
; Volume Attributes
;-----------------------------------------------------------

volAttrOnline   equ $8000       ; Volume is online
volAttrHardware equ $4000       ; Hardware volume
volAttrEjectable equ $2000      ; Ejectable media
volAttrBlock    equ $1000       ; Block device
volAttrWrite    equ $0800       ; Write enabled
volAttrRead     equ $0400       ; Read enabled

;-----------------------------------------------------------
; Device Status Codes
;-----------------------------------------------------------

dStatOnline     equ $0000       ; Device online
dStatOffline    equ $0001       ; Device offline
dStatNoDisk     equ $0002       ; No disk in drive
dStatWriteProt  equ $0003       ; Write protected
dStatDiskSwitch equ $0004       ; Disk switched

;-----------------------------------------------------------
; _GSGetVolume - Get volume information
;
; INPUT:
;   &pblock - Pointer to VolumeRec
;
; VolumeRec structure:
;   +0: pCount (word)
;   +2: devName (long) - pointer to device/volume name
;   +6: volName (long) - pointer to buffer for volume name
;   +10: totalBlocks (long) - total blocks on volume
;   +14: freeBlocks (long) - free blocks
;   +18: fileSysID (word) - filesystem ID
;   +20: blockSize (word) - block size in bytes
;-----------------------------------------------------------
        MACRO
&lab    _GSGetVolume &pblock
&lab    jsl $E100A8
        dc.w $2008
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSGetFreeSpace - Get free space on volume
;
; INPUT:
;   &volName = pointer to volume name (GS/OS string)
;
; OUTPUT:
;   A = free blocks (low word)
;   X = free blocks (high word)
;   C = set if error
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GSGetFreeSpace &volName
&lab    lda #5                  ; pCount for free blocks
        sta @gfs_pb
        lda #<&volName
        sta @gfs_pb+2
        lda #>&volName
        sta @gfs_pb+4
        stz @gfs_pb+6           ; volName output (not needed)
        stz @gfs_pb+8
        jsl $E100A8
        dc.w $2008              ; GSVolume
        dc.l @gfs_pb
        bcs @gfs_err
        lda @gfs_pb+14          ; freeBlocks low
        ldx @gfs_pb+16          ; freeBlocks high
        clc
        bra @gfs_done
@gfs_err
        lda #0
        tax
        sec
@gfs_done
        bra @gfs_exit
@gfs_pb ds 22
@gfs_exit
        MEND

;-----------------------------------------------------------
; _GSGetTotalBlocks - Get total blocks on volume
;
; INPUT:
;   &volName = pointer to volume name (GS/OS string)
;
; OUTPUT:
;   A = total blocks (low word)
;   X = total blocks (high word)
;   C = set if error
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GSGetTotalBlocks &volName
&lab    lda #4                  ; pCount for total blocks
        sta @gtb_pb
        lda #<&volName
        sta @gtb_pb+2
        lda #>&volName
        sta @gtb_pb+4
        stz @gtb_pb+6
        stz @gtb_pb+8
        jsl $E100A8
        dc.w $2008
        dc.l @gtb_pb
        bcs @gtb_err
        lda @gtb_pb+10          ; totalBlocks low
        ldx @gtb_pb+12          ; totalBlocks high
        clc
        bra @gtb_done
@gtb_err
        lda #0
        tax
        sec
@gtb_done
        bra @gtb_exit
@gtb_pb ds 18
@gtb_exit
        MEND

;-----------------------------------------------------------
; _GSGetBlockSize - Get block size of volume
;
; INPUT:
;   &volName = pointer to volume name (GS/OS string)
;
; OUTPUT:
;   A = block size in bytes
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSGetBlockSize &volName
&lab    lda #7                  ; pCount for blockSize
        sta @gbs_pb
        lda #<&volName
        sta @gbs_pb+2
        lda #>&volName
        sta @gbs_pb+4
        stz @gbs_pb+6
        stz @gbs_pb+8
        jsl $E100A8
        dc.w $2008
        dc.l @gbs_pb
        bcs @gbs_err
        lda @gbs_pb+20          ; blockSize
        clc
        bra @gbs_done
@gbs_err
        lda #0
        sec
@gbs_done
        bra @gbs_exit
@gbs_pb ds 22
@gbs_exit
        MEND

;-----------------------------------------------------------
; _GSGetFileSysID - Get filesystem ID of volume
;
; INPUT:
;   &volName = pointer to volume name (GS/OS string)
;
; OUTPUT:
;   A = filesystem ID
;   C = set if error
;
; Filesystem IDs:
;   $0001 = ProDOS/SOS
;   $0002 = DOS 3.3
;   $0003 = DOS 3.2
;   $0004 = Apple Pascal
;   $0005 = Macintosh MFS
;   $0006 = Macintosh HFS
;   $0007 = Lisa
;   $0008 = Apple CP/M
;   $0009 = Character FST
;   $000A = MS-DOS FAT
;   $000B = High Sierra
;   $000C = ISO 9660
;   $000D = AppleShare
;-----------------------------------------------------------
        MACRO
&lab    _GSGetFileSysID &volName
&lab    lda #6                  ; pCount for fileSysID
        sta @gfid_pb
        lda #<&volName
        sta @gfid_pb+2
        lda #>&volName
        sta @gfid_pb+4
        stz @gfid_pb+6
        stz @gfid_pb+8
        jsl $E100A8
        dc.w $2008
        dc.l @gfid_pb
        bcs @gfid_err
        lda @gfid_pb+18         ; fileSysID
        clc
        bra @gfid_done
@gfid_err
        lda #0
        sec
@gfid_done
        bra @gfid_exit
@gfid_pb ds 22
@gfid_exit
        MEND

;-----------------------------------------------------------
; _GSGetDeviceNum - Get device number from pathname
;
; INPUT:
;   &path = pointer to pathname or volume name
;
; OUTPUT:
;   A = device number
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSGetDeviceNum &path
&lab    lda #2
        sta @gdn_pb
        lda #<&path
        sta @gdn_pb+2
        lda #>&path
        sta @gdn_pb+4
        jsl $E100A8
        dc.w $2020              ; GSGetDevNum
        dc.l @gdn_pb
        bcs @gdn_err
        lda @gdn_pb+6           ; devNum
        clc
        bra @gdn_done
@gdn_err
        lda #0
        sec
@gdn_done
        bra @gdn_exit
@gdn_pb ds 8
@gdn_exit
        MEND

;-----------------------------------------------------------
; _GSEjectVolume - Eject removable media
;
; INPUT:
;   &volName = pointer to volume name
;
; OUTPUT:
;   C = set if error
;   A = error code
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSEjectVolume &volName
&lab    ; Get device number
        lda #2
        sta @ev_devpb
        lda #<&volName
        sta @ev_devpb+2
        lda #>&volName
        sta @ev_devpb+4
        jsl $E100A8
        dc.w $2020              ; GSGetDevNum
        dc.l @ev_devpb
        bcs @ev_done
        ; Issue eject control code
        lda #3
        sta @ev_ctlpb
        lda @ev_devpb+6         ; devNum
        sta @ev_ctlpb+2
        lda #$0002              ; controlCode for eject (drvr_eject)
        sta @ev_ctlpb+4
        stz @ev_ctlpb+6         ; controlList
        stz @ev_ctlpb+8
        jsl $E100A8
        dc.w $202E              ; DControl
        dc.l @ev_ctlpb
@ev_done
        bra @ev_exit
@ev_devpb ds 8
@ev_ctlpb ds 10
@ev_exit
        MEND

;-----------------------------------------------------------
; _GSGetDeviceStatus - Get device online status
;
; INPUT:
;   &devNum = device number
;
; OUTPUT:
;   A = status code (0=online, 1=offline, 2=no disk, etc.)
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSGetDeviceStatus &devNum
&lab    lda #3
        sta @gds_pb
        lda #&devNum
        sta @gds_pb+2
        lda #$0000              ; statusCode for online check
        sta @gds_pb+4
        stz @gds_pb+6           ; statusList
        stz @gds_pb+8
        jsl $E100A8
        dc.w $202D              ; DStatus
        dc.l @gds_pb
        bcs @gds_err
        lda @gds_pb+10          ; transferCount used as status
        clc
        bra @gds_done
@gds_err
        ; Check for specific errors
        cmp #drvrOffLine
        beq @gds_offline
        cmp #drvrNoDevice
        beq @gds_nodev
        sec
        bra @gds_done
@gds_offline
        lda #dStatOffline
        clc
        bra @gds_done
@gds_nodev
        lda #dStatNoDisk
        clc
@gds_done
        bra @gds_exit
@gds_pb ds 12
@gds_exit
        MEND

;-----------------------------------------------------------
; _GSIsVolumeOnline - Check if volume is online
;
; INPUT:
;   &volName = pointer to volume name
;
; OUTPUT:
;   C = set if volume is online
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSIsVolumeOnline &volName
&lab    ; Try to get volume info - success means online
        lda #2
        sta @ivo_pb
        lda #<&volName
        sta @ivo_pb+2
        lda #>&volName
        sta @ivo_pb+4
        stz @ivo_pb+6
        stz @ivo_pb+8
        jsl $E100A8
        dc.w $2008
        dc.l @ivo_pb
        bcs @ivo_offline
        sec                     ; Online
        bra @ivo_done
@ivo_offline
        clc
@ivo_done
        bra @ivo_exit
@ivo_pb ds 18
@ivo_exit
        MEND

;-----------------------------------------------------------
; _GSVolumeCount - Get count of mounted volumes
;
; OUTPUT:
;   A = number of mounted volumes
;
; Iterates through device list counting online volumes.
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GSVolumeCount
&lab    stz @vc_count
        lda #1                  ; Start with device 1
        sta @vc_dev
@vc_loop
        ; Try to get device info
        lda #4
        sta @vc_pb
        lda @vc_dev
        sta @vc_pb+2
        stz @vc_pb+4            ; devName buffer
        stz @vc_pb+6
        jsl $E100A8
        dc.w $202C              ; DInfo
        dc.l @vc_pb
        bcs @vc_done            ; No more devices
        ; Check if block device with volume
        lda @vc_pb+8            ; characteristics
        and #volAttrBlock
        beq @vc_next
        ; Count it
        inc @vc_count
@vc_next
        inc @vc_dev
        lda @vc_dev
        cmp #32                 ; Max reasonable devices
        bcc @vc_loop
@vc_done
        lda @vc_count
        bra @vc_exit
@vc_count ds 2
@vc_dev ds 2
@vc_pb ds 12
@vc_exit
        MEND

;-----------------------------------------------------------
; _GSSetVolumeName - Rename volume
;
; INPUT:
;   &oldName = pointer to current volume name
;   &newName = pointer to new volume name
;
; OUTPUT:
;   C = set if error
;   A = error code
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSSetVolumeName &oldName,&newName
&lab    ; Use ChangePath to rename volume
        lda #2
        sta @svn_pb
        lda #<&oldName
        sta @svn_pb+2
        lda #>&oldName
        sta @svn_pb+4
        lda #<&newName
        sta @svn_pb+6
        lda #>&newName
        sta @svn_pb+8
        jsl $E100A8
        dc.w $2004              ; GSChangePath
        dc.l @svn_pb
        bra @svn_exit
@svn_pb ds 10
@svn_exit
        MEND

;-----------------------------------------------------------
; _GSGetBootVolume - Get boot volume name
;
; INPUT:
;   &buffer = pointer to buffer for volume name
;             (must be GS/OS string buffer, >= 66 bytes)
;
; OUTPUT:
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSGetBootVolume &buffer
&lab    lda #1
        sta @gbv_pb
        lda #<&buffer
        sta @gbv_pb+2
        lda #>&buffer
        sta @gbv_pb+4
        jsl $E100A8
        dc.w $2028              ; GetBootVol
        dc.l @gbv_pb
        bra @gbv_exit
@gbv_pb ds 6
@gbv_exit
        MEND

;-----------------------------------------------------------
; _GSMountVolume - Bring volume online
;
; INPUT:
;   &devNum = device number to mount
;
; OUTPUT:
;   C = set if error (no disk, etc.)
;
; Uses DStatus ($202D) to query the device and trigger
; auto-mount of any inserted media.
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSMountVolume &devNum
&lab    lda #2
        sta @mv_pb
        lda &devNum
        sta @mv_pb+2
        lda #0                  ; statusCode = 0 (get status)
        sta @mv_pb+4
        jsl $E100A8
        dc.w $202D              ; DStatus
        dc.l @mv_pb
        bra @mv_exit
@mv_pb  ds 6
@mv_exit
        MEND

;-----------------------------------------------------------
; _GSFirstVolume - Start volume enumeration via DInfo
;
; INPUT:
;   &devName = buffer for device name (GS/OS string, 34+ bytes)
;
; OUTPUT:
;   A = device number (1-based)
;   X = device characteristics
;   C = set if no devices
;
; Call _GSNextVolume to get subsequent devices.
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GSFirstVolume &devName
&lab    lda #1
        sta @fv_devnum
        ; Set up DInfo parameter block
        lda #2                  ; pCount
        sta @fv_pb
        lda @fv_devnum
        sta @fv_pb+2            ; devNum
        lda #<&devName
        sta @fv_pb+4            ; devName pointer
        lda #>&devName
        sta @fv_pb+6
        jsl $E100A8
        dc.w $202C              ; DInfo
        dc.l @fv_pb
        bcs @fv_none
        lda @fv_devnum
        ldx @fv_pb+8            ; characteristics (if pCount allows)
        clc
        bra @fv_exit
@fv_none
        sec
        bra @fv_exit
@fv_devnum ds 2
@fv_pb  ds 12
@fv_exit
        MEND

;-----------------------------------------------------------
; _GSNextVolume - Continue volume enumeration
;
; INPUT:
;   A = previous device number
;   &devName = buffer for device name (GS/OS string, 34+ bytes)
;
; OUTPUT:
;   A = next device number
;   C = set if no more devices
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GSNextVolume &devName
&lab    inc a
        sta @nv_devnum
        ; Set up DInfo parameter block
        lda #2
        sta @nv_pb
        lda @nv_devnum
        sta @nv_pb+2
        lda #<&devName
        sta @nv_pb+4
        lda #>&devName
        sta @nv_pb+6
        jsl $E100A8
        dc.w $202C              ; DInfo
        dc.l @nv_pb
        bcs @nv_none
        lda @nv_devnum
        clc
        bra @nv_exit
@nv_none
        sec
        bra @nv_exit
@nv_devnum ds 2
@nv_pb  ds 12
@nv_exit
        MEND

