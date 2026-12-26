;-----------------------------------------------------------
; forks.macros.asm - GS/OS Resource Fork Macros
; Part of the Rosetta Standard Library
;
; Provides resource fork access for HFS and ProDOS 16/GS:
; - Data/resource fork open and selection
; - Fork information queries
; - Fork copy and manipulation
;-----------------------------------------------------------

;-----------------------------------------------------------
; GS/OS Fork Call Numbers
;-----------------------------------------------------------

GSOpenFork      equ $2010       ; Open file (with fork selection)
; GSGetFileInfo: defined once, in files.macros.asm (ROS-4: including both
; files redefined them -- an assembler warning in every such program)

;-----------------------------------------------------------
; Fork Types
;-----------------------------------------------------------

dataFork        equ $0000       ; Data fork
resourceFork    equ $0001       ; Resource fork

;-----------------------------------------------------------
; Resource fork request codes (for OpenRec.resourceNumber)
;-----------------------------------------------------------

openDataFork    equ $0000       ; Open data fork
openResourceFork equ $0001      ; Open resource fork
openAnyFork     equ $FFFF       ; Open either fork

;-----------------------------------------------------------
; _GSOpenDataFork - Open data fork explicitly
;
; INPUT:
;   &pblock - Pointer to OpenRec
;
; Sets resourceNumber to 0 before calling GSOpen.
; Parameter block needs pCount >= 15 for fork selection.
;-----------------------------------------------------------
        MACRO
&lab    _GSOpenDataFork &pblock
&lab    lda #openDataFork
        sta &pblock+26          ; resourceNumber field
        jsl $E100A8
        dc.w $2010
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _GSOpenResourceFork - Open resource fork
;
; INPUT:
;   &pblock - Pointer to OpenRec with pCount >= 15
;
; Opens the resource fork of a file. On ProDOS-format volumes,
; this opens the extended file (if present).
;-----------------------------------------------------------
        MACRO
&lab    _GSOpenResourceFork &pblock
&lab    lda #openResourceFork
        sta &pblock+26          ; resourceNumber field
        jsl $E100A8
        dc.w $2010
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; GET FILE INFO STRUCTURE (used for fork sizes)
;
; Fork sizes come from GetFileInfo ($2006), which returns:
;   +36: eof (long) - data fork size
;   +44: resourceEOF (long) - resource fork size
;
; Requires pCount >= 12 to get resourceEOF field.
; Full GetFileInfoRec is 52 bytes.
;-----------------------------------------------------------

FILEINFO_EOF       equ 36       ; Data fork EOF offset
FILEINFO_RSRCEOF   equ 44       ; Resource fork EOF offset
FILEINFO_SIZE      equ 52       ; Full parameter block size

;-----------------------------------------------------------
; _GSGetFileInfoForForks - Get file info including fork sizes
;
; INPUT:
;   &pblock - Pointer to GetFileInfoRec (52 bytes min)
;
; Returns file info including data/resource fork sizes.
; Use pCount = 12 to get resourceEOF.
;-----------------------------------------------------------
        MACRO
&lab    _GSGetFileInfoForForks &pblock
&lab    jsl $E100A8
        dc.w $2006              ; GetFileInfo
        dc.l &pblock
        MEND

;-----------------------------------------------------------
; _HasResourceFork - Check if file has resource fork
;
; INPUT:
;   &path = pointer to GS/OS pathname structure
;
; OUTPUT:
;   C = set if resource fork exists (size > 0)
;   A = resource fork size (low word) if exists
;
; Uses GetFileInfo to retrieve resource fork size.
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _HasResourceFork &path
&lab    ; Set up parameter block for GetFileInfo
        lda #12                 ; pCount = 12 (includes resourceEOF)
        sta @hrf_pblock
        lda #<&path
        sta @hrf_pblock+2
        lda #>&path
        sta @hrf_pblock+4
        ; Call GetFileInfo
        jsl $E100A8
        dc.w $2006              ; GetFileInfo
        dc.l @hrf_pblock
        bcs @hrf_no             ; Error = no fork
        ; Check resource fork size at offset +44
        lda @hrf_pblock+44      ; rsrc fork size low
        ora @hrf_pblock+46      ; rsrc fork size high
        beq @hrf_no
        lda @hrf_pblock+44
        sec
        bra @hrf_done
@hrf_no
        lda #0
        clc
@hrf_done
        bra @hrf_exit
@hrf_pblock ds 52               ; Full GetFileInfoRec
@hrf_exit
        MEND

;-----------------------------------------------------------
; _GetResourceForkSize - Get resource fork size
;
; INPUT:
;   &path = pointer to GS/OS pathname structure
;
; OUTPUT:
;   A = resource fork size (low word)
;   X = resource fork size (high word)
;   C = set if error
;
; Uses GetFileInfo to retrieve resource fork size.
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GetResourceForkSize &path
&lab    lda #12                 ; pCount = 12 for resourceEOF
        sta @grfs_pb
        lda #<&path
        sta @grfs_pb+2
        lda #>&path
        sta @grfs_pb+4
        jsl $E100A8
        dc.w $2006              ; GetFileInfo
        dc.l @grfs_pb
        bcs @grfs_err
        lda @grfs_pb+44         ; Resource fork EOF low
        ldx @grfs_pb+46         ; Resource fork EOF high
        clc
        bra @grfs_done
@grfs_err
        lda #0
        tax
        sec
@grfs_done
        bra @grfs_exit
@grfs_pb ds 52                  ; Full GetFileInfoRec
@grfs_exit
        MEND

;-----------------------------------------------------------
; _GetDataForkSize - Get data fork size
;
; INPUT:
;   &path = pointer to GS/OS pathname structure
;
; OUTPUT:
;   A = data fork size (low word)
;   X = data fork size (high word)
;   C = set if error
;
; Uses GetFileInfo to retrieve data fork size.
;
; CLOBBERS: A, X
;-----------------------------------------------------------
        MACRO
&lab    _GetDataForkSize &path
&lab    lda #10                 ; pCount = 10 for EOF
        sta @gdfs_pb
        lda #<&path
        sta @gdfs_pb+2
        lda #>&path
        sta @gdfs_pb+4
        jsl $E100A8
        dc.w $2006              ; GetFileInfo
        dc.l @gdfs_pb
        bcs @gdfs_err
        lda @gdfs_pb+36         ; Data fork EOF low
        ldx @gdfs_pb+38         ; Data fork EOF high
        clc
        bra @gdfs_done
@gdfs_err
        lda #0
        tax
        sec
@gdfs_done
        bra @gdfs_exit
@gdfs_pb ds 44                  ; GetFileInfoRec up to EOF
@gdfs_exit
        MEND

;-----------------------------------------------------------
; _CopyResourceFork - Copy resource fork between files
;
; INPUT:
;   &srcPath = source file pathname
;   &dstPath = destination file pathname
;   &buffer = temporary buffer (at least 4KB recommended)
;   &bufSize = buffer size
;
; Opens source resource fork, reads to buffer, writes to
; destination resource fork. Handles files larger than buffer.
;
; OUTPUT:
;   C = set if error
;   A = error code
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _CopyResourceFork &srcPath,&dstPath,&buffer,&bufSize
&lab    ; Open source resource fork
        lda #15                 ; pCount for fork selection
        sta @crf_srcOpen
        lda #<&srcPath
        sta @crf_srcOpen+2
        lda #>&srcPath
        sta @crf_srcOpen+4
        lda #readEnable
        sta @crf_srcOpen+6      ; requestAccess
        lda #openResourceFork
        sta @crf_srcOpen+26     ; resourceNumber
        jsl $E100A8
        dc.w $2010
        dc.l @crf_srcOpen
        bcs @crf_err
        lda @crf_srcOpen+8      ; refNum
        sta @crf_srcRef
        ; Open/create destination resource fork
        lda #15
        sta @crf_dstOpen
        lda #<&dstPath
        sta @crf_dstOpen+2
        lda #>&dstPath
        sta @crf_dstOpen+4
        lda #readWriteEnable
        sta @crf_dstOpen+6
        lda #openResourceFork
        sta @crf_dstOpen+26
        jsl $E100A8
        dc.w $2010
        dc.l @crf_dstOpen
        bcs @crf_closesrc
        lda @crf_dstOpen+8
        sta @crf_dstRef
        ; Copy loop
@crf_loop
        ; Read from source
        lda #4
        sta @crf_io
        lda @crf_srcRef
        sta @crf_io+2
        lda #<&buffer
        sta @crf_io+4
        lda #>&buffer
        sta @crf_io+6
        lda #<&bufSize
        sta @crf_io+8
        lda #>&bufSize
        sta @crf_io+10
        jsl $E100A8
        dc.w $2012              ; GSRead
        dc.l @crf_io
        bcs @crf_eofcheck
        ; Write to destination
        lda @crf_io+12          ; transferCount
        sta @crf_io+8           ; requestCount = transferCount
        lda @crf_io+14
        sta @crf_io+10
        lda @crf_dstRef
        sta @crf_io+2
        jsl $E100A8
        dc.w $2013              ; GSWrite
        dc.l @crf_io
        bcs @crf_closeboth
        ; Check if more to read
        lda @crf_io+12
        cmp #<&bufSize
        bne @crf_closeboth      ; Less than full read = done
        lda @crf_io+14
        cmp #>&bufSize
        bne @crf_closeboth
        bra @crf_loop
@crf_eofcheck
        cmp #eofEncountered
        beq @crf_closeboth      ; EOF is success
        ; Fall through to error
@crf_closeboth
        pha                     ; Save error
        ; Close destination
        lda #1
        sta @crf_close
        lda @crf_dstRef
        sta @crf_close+2
        jsl $E100A8
        dc.w $2014
        dc.l @crf_close
        pla
        bra @crf_closesrc2
@crf_closesrc
        pha
@crf_closesrc2
        ; Close source
        lda #1
        sta @crf_close
        lda @crf_srcRef
        sta @crf_close+2
        jsl $E100A8
        dc.w $2014
        dc.l @crf_close
        pla
        cmp #0
        beq @crf_ok
        sec
        bra @crf_done
@crf_ok
        clc
@crf_done
        bra @crf_exit
@crf_err
        sec
@crf_exit2
        bra @crf_exit
@crf_srcRef ds 2
@crf_dstRef ds 2
@crf_srcOpen ds 28              ; Full OpenRec
@crf_dstOpen ds 28
@crf_io ds 16                   ; IORecord
@crf_close ds 4
@crf_exit
        MEND

;-----------------------------------------------------------
; _DeleteResourceFork - Delete resource fork (truncate to 0)
;
; INPUT:
;   &path = pointer to GS/OS pathname structure
;
; Opens resource fork and sets EOF to 0, effectively
; deleting the resource fork content.
;
; OUTPUT:
;   C = set if error
;   A = error code
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _DeleteResourceFork &path
&lab    ; Open resource fork
        lda #15
        sta @drf_open
        lda #<&path
        sta @drf_open+2
        lda #>&path
        sta @drf_open+4
        lda #readWriteEnable
        sta @drf_open+6
        lda #openResourceFork
        sta @drf_open+26
        jsl $E100A8
        dc.w $2010
        dc.l @drf_open
        bcs @drf_done
        ; Set EOF to 0
        lda #3
        sta @drf_eof
        lda @drf_open+8         ; refNum
        sta @drf_eof+2
        stz @drf_eof+4          ; base = 0 (absolute)
        stz @drf_eof+6          ; displacement low
        stz @drf_eof+8          ; displacement high
        jsl $E100A8
        dc.w $2018              ; GSSetEOF
        dc.l @drf_eof
        pha                     ; Save error
        ; Close file
        lda #1
        sta @drf_close
        lda @drf_open+8
        sta @drf_close+2
        jsl $E100A8
        dc.w $2014
        dc.l @drf_close
        pla
        cmp #0
        bne @drf_err
        clc
        bra @drf_done
@drf_err
        sec
@drf_done
        bra @drf_exit
@drf_open ds 28
@drf_eof ds 10
@drf_close ds 4
@drf_exit
        MEND

;-----------------------------------------------------------
; _GetForkInfo - Get detailed fork information
;
; INPUT:
;   &path = pointer to GS/OS pathname
;   &info = pointer to ForkInfo structure to fill:
;           +0: dataSize (long)
;           +4: rsrcSize (long)
;           +8: hasResource (word, 0 or 1)
;
; OUTPUT:
;   C = set if error
;
; Uses GetFileInfo to retrieve fork sizes.
;
; CLOBBERS: A
;-----------------------------------------------------------
        MACRO
&lab    _GetForkInfo &path,&info
&lab    lda #12                 ; pCount = 12 for resourceEOF
        sta @gfi_pb
        lda #<&path
        sta @gfi_pb+2
        lda #>&path
        sta @gfi_pb+4
        jsl $E100A8
        dc.w $2006              ; GetFileInfo
        dc.l @gfi_pb
        bcs @gfi_err
        ; Copy data fork size from offset +36
        lda @gfi_pb+36
        sta &info
        lda @gfi_pb+38
        sta &info+2
        ; Copy resource fork size from offset +44
        lda @gfi_pb+44
        sta &info+4
        lda @gfi_pb+46
        sta &info+6
        ; Set hasResource flag
        lda @gfi_pb+44
        ora @gfi_pb+46
        beq @gfi_norsrc
        lda #1
        bra @gfi_setflag
@gfi_norsrc
        lda #0
@gfi_setflag
        sta &info+8
        clc
        bra @gfi_done
@gfi_err
        sec
@gfi_done
        bra @gfi_exit
@gfi_pb ds 52                   ; Full GetFileInfoRec
@gfi_exit
        MEND


