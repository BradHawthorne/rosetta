;-----------------------------------------------------------
; files.macros.asm - GS/OS File System Macros
; Part of the Rosetta Standard Library
;-----------------------------------------------------------

;-----------------------------------------------------------
; GS/OS Call Numbers
;-----------------------------------------------------------

; Class 1 (GS/OS) numbers.  These were the class-0 (ProDOS 16) numbers, which
; select the P16 parameter-block layout and so mis-handle the GS/OS (pCount-first)
; blocks every macro here builds.  Checked by scripts/check_gsos_macros.py.
GSCreate        equ $2001       ; Create file/directory
GSDestroy       equ $2002       ; Delete file/directory
GSChangePath    equ $2004       ; Rename/move file
GSSetFileInfo   equ $2005       ; Set file info
GSGetFileInfo   equ $2006       ; Get file info
GSVolume        equ $2008       ; Get volume info
GSSetPrefix     equ $2009       ; Set prefix
GSGetPrefix     equ $200A       ; Get prefix
GSClearBackup   equ $200B       ; Clear backup bit
GSOpen          equ $2010       ; Open file
GSNewLine       equ $2011       ; Set newline mode
GSRead          equ $2012       ; Read from file
GSWrite         equ $2013       ; Write to file
GSClose         equ $2014       ; Close file
GSFlush         equ $2015       ; Flush file
GSSetMark       equ $2016       ; Set file position
GSGetMark       equ $2017       ; Get file position
GSSetEOF        equ $2018       ; Set end of file
GSGetEOF        equ $2019       ; Get end of file
GSSetLevel      equ $201A       ; Set file level
GSGetLevel      equ $201B       ; Get file level
GSGetDirEntry   equ $201C       ; Get directory entry
GSQuit          equ $2029       ; Quit to ProDOS
; GSGetVersion, GSExpandPath: defined once, in system.macros.asm (ROS-4: including both
; files redefined them -- an assembler warning in every such program)

; Class 1 (GS/OS specific)
GSGetBootVol    equ $2028       ; Get boot volume name
GSFSTSpecific   equ $2033       ; FST-specific call

;-----------------------------------------------------------
; File Access Modes
;-----------------------------------------------------------

readEnable      equ $0001       ; Read access
writeEnable     equ $0002       ; Write access
readWriteEnable equ $0003       ; Read/write access
fileInvisible   equ $0004       ; File is invisible
backupNeeded    equ $0020       ; Backup needed flag
destroyEnable   equ $0080       ; Destroy enabled
renameEnable    equ $0040       ; Rename enabled

;-----------------------------------------------------------
; File Types
;-----------------------------------------------------------

TYP_NON         equ $00         ; Typeless
TYP_BAD         equ $01         ; Bad block file
TYP_PCD         equ $02         ; Pascal code
TYP_PTX         equ $03         ; Pascal text
TYP_TXT         equ $04         ; ASCII text
TYP_PDA         equ $05         ; Pascal data
TYP_BIN         equ $06         ; Binary
TYP_FNT         equ $07         ; Font
TYP_FOT         equ $08         ; Graphics screen
TYP_BA3         equ $09         ; Business BASIC program
TYP_DA3         equ $0A         ; Business BASIC data
TYP_WPF         equ $0B         ; Word processor
TYP_SOS         equ $0C         ; SOS system
TYP_DIR         equ $0F         ; Directory
TYP_RPD         equ $10         ; RPS data
TYP_RPI         equ $11         ; RPS index
TYP_AFD         equ $12         ; AppleFile discard
TYP_AFM         equ $13         ; AppleFile model
TYP_AFR         equ $14         ; AppleFile report
TYP_SCL         equ $15         ; Screen library
TYP_ADB         equ $19         ; AppleWorks database
TYP_AWP         equ $1A         ; AppleWorks word processor
TYP_ASP         equ $1B         ; AppleWorks spreadsheet
TYP_GSB         equ $AB         ; GS BASIC program
TYP_TDF         equ $AC         ; GS BASIC TDF
TYP_BDF         equ $AD         ; GS BASIC BDF
TYP_SRC         equ $B0         ; Source file
TYP_OBJ         equ $B1         ; Object file
TYP_LIB         equ $B2         ; Library file
TYP_S16         equ $B3         ; GS/OS application
TYP_RTL         equ $B4         ; Runtime library
TYP_EXE         equ $B5         ; ProDOS 8 application
TYP_STR         equ $B6         ; STRS (string resource)
TYP_TSF         equ $B7         ; TSF (tool set file)
TYP_NDA         equ $B8         ; New desk accessory
TYP_CDA         equ $B9         ; Classic desk accessory
TYP_TOL         equ $BA         ; Tool
TYP_DVR         equ $BB         ; GS/OS device driver
TYP_LDF         equ $BC         ; GS/OS loader file
TYP_FST         equ $BD         ; GS/OS FST
TYP_DOC         equ $BF         ; Document
TYP_PNT         equ $C0         ; Packed super hi-res
TYP_PIC         equ $C1         ; Super hi-res picture
TYP_ANI         equ $C2         ; Animation
TYP_PAL         equ $C3         ; Palette
TYP_SND         equ $D8         ; Sound file
TYP_CMD         equ $F0         ; ProDOS added command
TYP_OS          equ $F9         ; Operating system
TYP_INT         equ $FA         ; Integer BASIC
TYP_IVR         equ $FB         ; Integer BASIC variables
TYP_BAS         equ $FC         ; Applesoft BASIC
TYP_VAR         equ $FD         ; Applesoft variables
TYP_REL         equ $FE         ; Relocatable
TYP_SYS         equ $FF         ; ProDOS system

;-----------------------------------------------------------
; Error Codes
;-----------------------------------------------------------

noError         equ $0000       ; No error
badSystemCall   equ $0001       ; Bad system call number
invalidPcount   equ $0004       ; Invalid parameter count
gsosActive      equ $0007       ; GS/OS already active
devNotFound     equ $0010       ; Device not found
invalidDevNum   equ $0011       ; Invalid device number
drvrBadReq      equ $0020       ; Bad request
drvrBadCode     equ $0021       ; Bad device code
drvrBadParm     equ $0022       ; Bad device parameter
drvrNotOpen     equ $0023       ; Device not open
drvrPriorOpen   equ $0024       ; Device already open
irqTableFull    equ $0025       ; IRQ table full
drvrNoResrc     equ $0026       ; No driver resources
drvrIOError     equ $0027       ; Device I/O error
drvrNoDevice    equ $0028       ; No device connected
drvrBusy        equ $0029       ; Driver is busy
drvrWrtProt     equ $002B       ; Write protected
drvrBadCount    equ $002C       ; Bad byte count
drvrBadBlock    equ $002D       ; Bad block number
drvrDiskSwitch  equ $002E       ; Disk switched
drvrOffLine     equ $002F       ; Device offline
badPathSyntax   equ $0040       ; Bad pathname syntax
invalidRefNum   equ $0043       ; Invalid reference number
pathNotFound    equ $0044       ; Pathname not found
volNotFound     equ $0045       ; Volume not found
fileNotFound    equ $0046       ; File not found
dupPathname     equ $0047       ; Duplicate pathname
volumeFull      equ $0048       ; Volume full
volDirFull      equ $0049       ; Volume directory full
versionError    equ $004A       ; Version error
badStoreType    equ $004B       ; Bad storage type
eofEncountered  equ $004C       ; End of file
outOfRange      equ $004D       ; Position out of range
invalidAccess   equ $004E       ; Invalid access
buffTooSmall    equ $004F       ; Buffer too small
fileBusy        equ $0050       ; File busy
dirError        equ $0051       ; Directory error
unknownVol      equ $0052       ; Unknown volume type
paramRangeErr   equ $0053       ; Parameter out of range
outOfMem        equ $0054       ; Out of memory
dupVolume       equ $0057       ; Duplicate volume
notBlockDev     equ $0058       ; Not a block device
invalidLevel    equ $0059       ; Invalid level
damagedBitMap   equ $005A       ; Damaged volume bit map
badPathNames    equ $005B       ; Bad pathnames
notSystemFile   equ $005C       ; Not a system file
osUnsupported   equ $005D       ; OS not supported
stackOverflow   equ $005F       ; Stack overflow
dataUnavail     equ $0060       ; Data unavailable
endOfDir        equ $0061       ; End of directory
invalidClass    equ $0062       ; Invalid class number
resForkNotFound equ $0063       ; Resource fork not found
invalidFSTID    equ $0064       ; Invalid FST ID
invalidFSTop    equ $0065       ; Invalid FST operation
fstCaution      equ $0066       ; FST caution

;-----------------------------------------------------------
; Inline GS/OS Call Macro (Class 1)
;
; USAGE:
;   _GSOS callnum,pblock
;-----------------------------------------------------------
        MACRO
&lab    _GSOS &callnum,&pblock
&lab    jsl $E100A8
        dc.w &callnum
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; Inline ProDOS 16 Call Macro (Class 0)
;
; USAGE:
;   _P16 callnum,pblock
;-----------------------------------------------------------
        MACRO
&lab    _P16 &callnum,&pblock
&lab    jsl $E100A8
        dc.w &callnum
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; Stack-based GS/OS Call Macro
;
; USAGE:
;   _GSStack callnum
;   (push parameters before call)
;-----------------------------------------------------------
        MACRO
&lab    _GSStack &callnum
&lab    ldx #&callnum
        jsl $E100B0
        MEND

;-----------------------------------------------------------
; _GSCreate - Create file or directory
;
; INPUT:
;   &pblock - Pointer to CreateRec
;-----------------------------------------------------------
        MACRO
&lab    _GSCreate &pblock
&lab    jsl $E100A8
        dc.w $2001
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSDestroy - Delete file or directory
;
; INPUT:
;   &pblock - Pointer to DestroyRec
;-----------------------------------------------------------
        MACRO
&lab    _GSDestroy &pblock
&lab    jsl $E100A8
        dc.w $2002
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSOpen - Open file
;
; INPUT:
;   &pblock - Pointer to OpenRec
;-----------------------------------------------------------
        MACRO
&lab    _GSOpen &pblock
&lab    jsl $E100A8
        dc.w $2010
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSClose - Close file
;
; INPUT:
;   &pblock - Pointer to CloseRec
;-----------------------------------------------------------
        MACRO
&lab    _GSClose &pblock
&lab    jsl $E100A8
        dc.w $2014
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSRead - Read from file
;
; INPUT:
;   &pblock - Pointer to IORecord
;-----------------------------------------------------------
        MACRO
&lab    _GSRead &pblock
&lab    jsl $E100A8
        dc.w $2012
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSWrite - Write to file
;
; INPUT:
;   &pblock - Pointer to IORecord
;-----------------------------------------------------------
        MACRO
&lab    _GSWrite &pblock
&lab    jsl $E100A8
        dc.w $2013
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSFlush - Flush file
;
; INPUT:
;   &pblock - Pointer to FlushRec
;-----------------------------------------------------------
        MACRO
&lab    _GSFlush &pblock
&lab    jsl $E100A8
        dc.w $2015
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSGetMark - Get file position
;
; INPUT:
;   &pblock - Pointer to PositionRec
;-----------------------------------------------------------
        MACRO
&lab    _GSGetMark &pblock
&lab    jsl $E100A8
        dc.w $2017
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSSetMark - Set file position
;
; INPUT:
;   &pblock - Pointer to PositionRec
;-----------------------------------------------------------
        MACRO
&lab    _GSSetMark &pblock
&lab    jsl $E100A8
        dc.w $2016
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSGetEOF - Get end of file position
;
; INPUT:
;   &pblock - Pointer to EOFRec
;-----------------------------------------------------------
        MACRO
&lab    _GSGetEOF &pblock
&lab    jsl $E100A8
        dc.w $2019
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSSetEOF - Set end of file position
;
; INPUT:
;   &pblock - Pointer to SetPositionRec
;-----------------------------------------------------------
        MACRO
&lab    _GSSetEOF &pblock
&lab    jsl $E100A8
        dc.w $2018
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSGetFileInfo - Get file information
;
; INPUT:
;   &pblock - Pointer to FileInfoRec
;-----------------------------------------------------------
        MACRO
&lab    _GSGetFileInfo &pblock
&lab    jsl $E100A8
        dc.w $2006
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSSetFileInfo - Set file information
;
; INPUT:
;   &pblock - Pointer to FileInfoRec
;-----------------------------------------------------------
        MACRO
&lab    _GSSetFileInfo &pblock
&lab    jsl $E100A8
        dc.w $2005
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSChangePath - Rename or move file
;
; INPUT:
;   &pblock - Pointer to ChangePathRec
;-----------------------------------------------------------
        MACRO
&lab    _GSChangePath &pblock
&lab    jsl $E100A8
        dc.w $2004
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSGetDirEntry - Get directory entry
;
; INPUT:
;   &pblock - Pointer to DirEntryRec
;-----------------------------------------------------------
        MACRO
&lab    _GSGetDirEntry &pblock
&lab    jsl $E100A8
        dc.w $201C
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSVolume - Get volume information
;
; INPUT:
;   &pblock - Pointer to VolumeRec
;-----------------------------------------------------------
        MACRO
&lab    _GSVolume &pblock
&lab    jsl $E100A8
        dc.w $2008
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSSetPrefix - Set prefix
;
; INPUT:
;   &pblock - Pointer to PrefixRec
;-----------------------------------------------------------
        MACRO
&lab    _GSSetPrefix &pblock
&lab    jsl $E100A8
        dc.w $2009
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSGetPrefix - Get prefix
;
; INPUT:
;   &pblock - Pointer to PrefixRec
;-----------------------------------------------------------
        MACRO
&lab    _GSGetPrefix &pblock
&lab    jsl $E100A8
        dc.w $200A
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSQuit - Quit application
;
; INPUT:
;   &pblock - Pointer to QuitRec (or 0)
;-----------------------------------------------------------
        MACRO
&lab    _GSQuit &pblock
&lab    jsl $E100A8
        dc.w $2029
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSGetBootVol - Get boot volume name
;
; INPUT:
;   &pblock - Pointer to GetBootVolRec
;-----------------------------------------------------------
        MACRO
&lab    _GSGetBootVol &pblock
&lab    jsl $E100A8
        dc.w $2028
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; EXTENDED FILE OPERATIONS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _GSGetCreator - Get file creator type (auxType)
;
; INPUT:
;   &path = pointer to GS/OS pathname
;
; OUTPUT:
;   A = auxType (creator/aux type, low word)
;   X = auxType (high word)
;   C = set if error
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GSGetCreator &path
&lab    lda #4                  ; pCount for auxType
        sta @gc_pb
        lda #<&path
        sta @gc_pb+2
        lda #>&path
        sta @gc_pb+4
        jsl $E100A8
        dc.w $2006              ; GetFileInfo
        dc.l @gc_pb
        bcs @gc_err
        lda @gc_pb+14           ; auxType low
        ldx @gc_pb+16           ; auxType high
        clc
        bra @gc_done
@gc_err
        lda #0
        tax
        sec
@gc_done
        bra @gc_exit
@gc_pb ds 18
@gc_exit
        MEND

;-----------------------------------------------------------
; _GSSetCreator - Set file creator type (auxType)
;
; INPUT:
;   &path = pointer to GS/OS pathname
;   A = auxType low word
;   X = auxType high word
;
; OUTPUT:
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSSetCreator &path
&lab    sta @sc_aux
        stx @sc_aux+2
        ; Get current file info first
        lda #4
        sta @sc_pb
        lda #<&path
        sta @sc_pb+2
        lda #>&path
        sta @sc_pb+4
        jsl $E100A8
        dc.w $2006
        dc.l @sc_pb
        bcs @sc_done
        ; Set new auxType
        lda @sc_aux
        sta @sc_pb+14
        lda @sc_aux+2
        sta @sc_pb+16
        ; Write back
        jsl $E100A8
        dc.w $2005              ; SetFileInfo
        dc.l @sc_pb
@sc_done
        bra @sc_exit
@sc_aux ds 4
@sc_pb ds 18
@sc_exit
        MEND

;-----------------------------------------------------------
; _GSGetModTime - Get file modification time
;
; INPUT:
;   &path = pointer to GS/OS pathname
;
; OUTPUT:
;   A = mod date (ProDOS format, low word)
;   X = mod time (ProDOS format, high word)
;   C = set if error
;
; ProDOS date format:
;   Bits 0-4: Day (1-31)
;   Bits 5-8: Month (1-12)
;   Bits 9-15: Year (0-127, relative to 1900)
;
; ProDOS time format:
;   Bits 0-5: Minutes (0-59)
;   Bits 8-12: Hours (0-23)
;-----------------------------------------------------------
        MACRO
&lab    _GSGetModTime &path
&lab    lda #6                  ; pCount for modDateTime
        sta @gmt_pb
        lda #<&path
        sta @gmt_pb+2
        lda #>&path
        sta @gmt_pb+4
        jsl $E100A8
        dc.w $2006
        dc.l @gmt_pb
        bcs @gmt_err
        lda @gmt_pb+22          ; modDateTime low (date)
        ldx @gmt_pb+24          ; modDateTime high (time)
        clc
        bra @gmt_done
@gmt_err
        lda #0
        tax
        sec
@gmt_done
        bra @gmt_exit
@gmt_pb ds 26
@gmt_exit
        MEND

;-----------------------------------------------------------
; _GSGetCreateTime - Get file creation time
;
; INPUT:
;   &path = pointer to GS/OS pathname
;
; OUTPUT:
;   A = create date (ProDOS format)
;   X = create time (ProDOS format)
;   C = set if error
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GSGetCreateTime &path
&lab    lda #7                  ; pCount for createDateTime
        sta @gct_pb
        lda #<&path
        sta @gct_pb+2
        lda #>&path
        sta @gct_pb+4
        jsl $E100A8
        dc.w $2006
        dc.l @gct_pb
        bcs @gct_err
        lda @gct_pb+26          ; createDateTime low
        ldx @gct_pb+28          ; createDateTime high
        clc
        bra @gct_done
@gct_err
        lda #0
        tax
        sec
@gct_done
        bra @gct_exit
@gct_pb ds 30
@gct_exit
        MEND

;-----------------------------------------------------------
; _GSSetModTime - Set file modification time
;
; INPUT:
;   &path = pointer to GS/OS pathname
;   A = mod date (ProDOS format)
;   X = mod time (ProDOS format)
;
; OUTPUT:
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSSetModTime &path
&lab    sta @smt_date
        stx @smt_time
        ; Get current file info
        lda #6
        sta @smt_pb
        lda #<&path
        sta @smt_pb+2
        lda #>&path
        sta @smt_pb+4
        jsl $E100A8
        dc.w $2006
        dc.l @smt_pb
        bcs @smt_done
        ; Update mod time
        lda @smt_date
        sta @smt_pb+22
        lda @smt_time
        sta @smt_pb+24
        ; Write back
        jsl $E100A8
        dc.w $2005
        dc.l @smt_pb
@smt_done
        bra @smt_exit
@smt_date ds 2
@smt_time ds 2
@smt_pb ds 26
@smt_exit
        MEND

;-----------------------------------------------------------
; _GSLockFile - Lock file (set access to read-only)
;
; INPUT:
;   &path = pointer to GS/OS pathname
;
; OUTPUT:
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSLockFile &path
&lab    lda #3
        sta @lf_pb
        lda #<&path
        sta @lf_pb+2
        lda #>&path
        sta @lf_pb+4
        jsl $E100A8
        dc.w $2006              ; GetFileInfo
        dc.l @lf_pb
        bcs @lf_done
        ; Clear write, destroy, rename bits
        lda @lf_pb+6            ; access
        and #$FF-(writeEnable+destroyEnable+renameEnable)
        sta @lf_pb+6
        jsl $E100A8
        dc.w $2005              ; SetFileInfo
        dc.l @lf_pb
@lf_done
        bra @lf_exit
@lf_pb ds 10
@lf_exit
        MEND

;-----------------------------------------------------------
; _GSUnlockFile - Unlock file (restore full access)
;
; INPUT:
;   &path = pointer to GS/OS pathname
;
; OUTPUT:
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSUnlockFile &path
&lab    lda #3
        sta @uf_pb
        lda #<&path
        sta @uf_pb+2
        lda #>&path
        sta @uf_pb+4
        jsl $E100A8
        dc.w $2006
        dc.l @uf_pb
        bcs @uf_done
        ; Set all access bits
        lda @uf_pb+6
        ora #readWriteEnable+destroyEnable+renameEnable
        sta @uf_pb+6
        jsl $E100A8
        dc.w $2005
        dc.l @uf_pb
@uf_done
        bra @uf_exit
@uf_pb ds 10
@uf_exit
        MEND

;-----------------------------------------------------------
; _GSIsLocked - Check if file is locked
;
; INPUT:
;   &path = pointer to GS/OS pathname
;
; OUTPUT:
;   C = set if file is locked (read-only)
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSIsLocked &path
&lab    lda #3
        sta @il_pb
        lda #<&path
        sta @il_pb+2
        lda #>&path
        sta @il_pb+4
        jsl $E100A8
        dc.w $2006
        dc.l @il_pb
        bcs @il_no              ; Error = assume not locked
        ; Check write bit
        lda @il_pb+6
        and #writeEnable
        bne @il_no              ; Write enabled = not locked
        sec                     ; Locked
        bra @il_done
@il_no
        clc
@il_done
        bra @il_exit
@il_pb ds 10
@il_exit
        MEND

;-----------------------------------------------------------
; _GSIsDirectory - Check if path is a directory
;
; INPUT:
;   &path = pointer to GS/OS pathname
;
; OUTPUT:
;   C = set if path is a directory
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSIsDirectory &path
&lab    lda #3
        sta @id_pb
        lda #<&path
        sta @id_pb+2
        lda #>&path
        sta @id_pb+4
        jsl $E100A8
        dc.w $2006
        dc.l @id_pb
        bcs @id_no
        ; Check file type
        lda @id_pb+8            ; fileType
        cmp #TYP_DIR
        beq @id_yes
@id_no
        clc
        bra @id_done
@id_yes
        sec
@id_done
        bra @id_exit
@id_pb ds 12
@id_exit
        MEND

;-----------------------------------------------------------
; _GSMakeDir - Create directory
;
; INPUT:
;   &path = pointer to GS/OS pathname for new directory
;
; OUTPUT:
;   C = set if error
;   A = error code
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSMakeDir &path
&lab    lda #5
        sta @md_pb
        lda #<&path
        sta @md_pb+2
        lda #>&path
        sta @md_pb+4
        lda #$00C3              ; access = full
        sta @md_pb+6
        lda #TYP_DIR            ; fileType = directory
        sta @md_pb+8
        stz @md_pb+10           ; auxType
        stz @md_pb+12
        ; storageType = directory ($0D)
        ; (handled automatically by GS/OS based on fileType)
        jsl $E100A8
        dc.w $2001              ; GSCreate
        dc.l @md_pb
        bra @md_exit
@md_pb ds 14
@md_exit
        MEND

;-----------------------------------------------------------
; _GSRemoveDir - Remove empty directory
;
; INPUT:
;   &path = pointer to GS/OS pathname
;
; OUTPUT:
;   C = set if error (directory not empty, etc.)
;   A = error code
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSRemoveDir &path
&lab    lda #1
        sta @rd_pb
        lda #<&path
        sta @rd_pb+2
        lda #>&path
        sta @rd_pb+4
        jsl $E100A8
        dc.w $2002              ; GSDestroy
        dc.l @rd_pb
        bra @rd_exit
@rd_pb ds 6
@rd_exit
        MEND

;-----------------------------------------------------------
; _GSClearPrefix - Clear a prefix slot
;
; INPUT:
;   &prefixNum = prefix number to clear (0-31)
;
; OUTPUT:
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSClearPrefix &prefixNum
&lab    ; Set prefix to empty string
        lda #2
        sta @cp_pb
        lda #&prefixNum
        sta @cp_pb+2
        lda #<@cp_empty
        sta @cp_pb+4
        lda #>@cp_empty
        sta @cp_pb+6
        jsl $E100A8
        dc.w $2009              ; GSSetPrefix
        dc.l @cp_pb
        bra @cp_exit
@cp_empty
        dc.w 0                  ; Empty GS/OS string (length = 0)
@cp_pb ds 8
@cp_exit
        MEND

;-----------------------------------------------------------
; _GSFileExists - Check if file exists
;
; INPUT:
;   &path = pointer to GS/OS pathname
;
; OUTPUT:
;   C = set if file exists
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSFileExists &path
&lab    lda #2
        sta @fe_pb
        lda #<&path
        sta @fe_pb+2
        lda #>&path
        sta @fe_pb+4
        jsl $E100A8
        dc.w $2006              ; GetFileInfo
        dc.l @fe_pb
        bcs @fe_no
        sec                     ; Exists
        bra @fe_done
@fe_no
        clc
@fe_done
        bra @fe_exit
@fe_pb ds 8
@fe_exit
        MEND

;-----------------------------------------------------------
; _GSGetFileType - Get file type
;
; INPUT:
;   &path = pointer to GS/OS pathname
;
; OUTPUT:
;   A = file type (TYP_* constant)
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSGetFileType &path
&lab    lda #3
        sta @gft_pb
        lda #<&path
        sta @gft_pb+2
        lda #>&path
        sta @gft_pb+4
        jsl $E100A8
        dc.w $2006
        dc.l @gft_pb
        bcs @gft_err
        lda @gft_pb+8           ; fileType
        clc
        bra @gft_done
@gft_err
        lda #0
        sec
@gft_done
        bra @gft_exit
@gft_pb ds 12
@gft_exit
        MEND

;-----------------------------------------------------------
; _GSSetFileType - Set file type
;
; INPUT:
;   &path = pointer to GS/OS pathname
;   A = file type (TYP_* constant)
;
; OUTPUT:
;   C = set if error
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSSetFileType &path
&lab    sta @sft_type
        ; Get current info
        lda #3
        sta @sft_pb
        lda #<&path
        sta @sft_pb+2
        lda #>&path
        sta @sft_pb+4
        jsl $E100A8
        dc.w $2006
        dc.l @sft_pb
        bcs @sft_done
        ; Set new type
        lda @sft_type
        sta @sft_pb+8
        jsl $E100A8
        dc.w $2005
        dc.l @sft_pb
@sft_done
        bra @sft_exit
@sft_type ds 2
@sft_pb ds 12
@sft_exit
        MEND

;-----------------------------------------------------------
; _GSDirEntryCount - Get number of entries in a directory
;
; INPUT:
;   &path = pointer to directory pathname (GS/OS string)
;
; OUTPUT:
;   A = number of entries in directory
;   C = set if error (not a directory, etc.)
;
; Opens the directory, reads entry count via GetDirEntry
; with entryNum=0, then closes.
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GSDirEntryCount &path
&lab
        ; Open the directory
        lda #3
        sta @dec_opb
        lda #<&path
        sta @dec_opb+2
        lda #>&path
        sta @dec_opb+4
        lda #1                  ; requestAccess = read
        sta @dec_opb+6
        jsl $E100A8
        dc.w $2010              ; Open
        dc.l @dec_opb
        bcs @dec_err
        ; Get refNum
        lda @dec_opb+8          ; refNum returned here (pCount>=4)
        sta @dec_ref
        ; GetDirEntry with entryNum=0 to get count
        lda #6
        sta @dec_dpb            ; pCount
        lda @dec_ref
        sta @dec_dpb+2          ; refNum
        lda #0                  ; flags
        sta @dec_dpb+4
        lda #0                  ; base
        sta @dec_dpb+6
        lda #0                  ; displacement
        sta @dec_dpb+8
        stz @dec_dpb+10         ; name pointer (not needed)
        stz @dec_dpb+12
        jsl $E100A8
        dc.w $201C              ; GetDirEntry
        dc.l @dec_dpb
        bcs @dec_close
        lda @dec_dpb+14         ; entryNum field = total entries
        sta @dec_count
@dec_close
        ; Close the directory
        lda #1
        sta @dec_cpb
        lda @dec_ref
        sta @dec_cpb+2
        jsl $E100A8
        dc.w $2014              ; Close
        dc.l @dec_cpb
        lda @dec_count
        clc
        bra @dec_exit
@dec_err
        sec
        bra @dec_exit
@dec_ref   ds 2
@dec_count ds 2
@dec_opb   ds 10
@dec_dpb   ds 16
@dec_cpb   ds 4
@dec_exit
        MEND

;-----------------------------------------------------------
; _GSGetPrefixCount - Get count of non-empty prefixes
;
; OUTPUT:
;   A = number of active (non-empty) prefixes (0-8)
;   C = always clear
;
; Checks prefix slots 0-7 (the standard set).
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _GSGetPrefixCount
&lab    stz @gpc_count
        stz @gpc_slot
@gpc_loop
        lda @gpc_slot
        cmp #8
        bcs @gpc_done
        ; Set up GetPrefix pblock
        lda #2
        sta @gpc_pb
        lda @gpc_slot
        sta @gpc_pb+2           ; prefixNum
        lda #<@gpc_buf
        sta @gpc_pb+4           ; buffer pointer
        lda #>@gpc_buf
        sta @gpc_pb+6
        lda #64                 ; buffer length
        sta @gpc_buf
        jsl $E100A8
        dc.w $200A              ; GetPrefix
        dc.l @gpc_pb
        bcs @gpc_next           ; Error = empty slot
        ; Check if returned length > 0
        lda @gpc_buf+2          ; Returned length
        beq @gpc_next
        inc @gpc_count
@gpc_next
        inc @gpc_slot
        bra @gpc_loop
@gpc_done
        lda @gpc_count
        clc
        bra @gpc_exit
@gpc_count ds 2
@gpc_slot  ds 2
@gpc_pb    ds 8
@gpc_buf   ds 68
@gpc_exit
        MEND

;-----------------------------------------------------------
; _GSExpandPath - Expand path resolving prefixes
;
; INPUT:
;   &inPath  = input pathname (GS/OS string)
;   &outPath = output buffer for expanded path (GS/OS string)
;   &outSize = size of output buffer
;
; OUTPUT:
;   C = set if error
;   outPath filled with fully-resolved pathname
;
; Uses ExpandPath ($200E) GS/OS call.
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GSExpandPath &inPath,&outPath,&outSize
&lab    lda #3
        sta @ep_pb
        lda #<&inPath
        sta @ep_pb+2
        lda #>&inPath
        sta @ep_pb+4
        lda #<&outPath
        sta @ep_pb+6
        lda #>&outPath
        sta @ep_pb+8
        lda &outSize
        sta &outPath            ; Set buffer size field
        jsl $E100A8
        dc.w $200E              ; ExpandPath
        dc.l @ep_pb
        bra @ep_exit
@ep_pb  ds 10
@ep_exit
        MEND

