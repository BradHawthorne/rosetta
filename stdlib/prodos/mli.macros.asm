;-----------------------------------------------------------
; mli.macros.asm - ProDOS 8 MLI (Machine Language Interface) Macros
; Part of the Rosetta Standard Library
;
; These macros provide access to ProDOS 8 system calls.
; For use with 6502/65C02 (Apple IIe/IIc) or 65816 in
; emulation mode (Apple IIgs running ProDOS 8).
;
; USAGE:
;   _MLI_Open OpenParms
;   bcs error
;
; All MLI calls:
;   - Return with carry clear on success
;   - Return with carry set on error, A = error code
;-----------------------------------------------------------

;-----------------------------------------------------------
; MLI Entry Point
;-----------------------------------------------------------

MLI             equ $BF00       ; ProDOS MLI entry point

;-----------------------------------------------------------
; MLI Call Numbers
;-----------------------------------------------------------

; Housekeeping Calls
MLI_CREATE      equ $C0         ; Create file/directory
MLI_DESTROY     equ $C1         ; Delete file/directory
MLI_RENAME      equ $C2         ; Rename file/directory
MLI_SET_INFO    equ $C3         ; Set file info
MLI_GET_INFO    equ $C4         ; Get file info
MLI_ONLINE      equ $C5         ; Get online volume list
MLI_SET_PREFIX  equ $C6         ; Set current prefix
MLI_GET_PREFIX  equ $C7         ; Get current prefix

; File Operations
MLI_OPEN        equ $C8         ; Open file
MLI_NEWLINE     equ $C9         ; Set newline mode
MLI_READ        equ $CA         ; Read from file
MLI_WRITE       equ $CB         ; Write to file
MLI_CLOSE       equ $CC         ; Close file
MLI_FLUSH       equ $CD         ; Flush file buffer
MLI_SET_MARK    equ $CE         ; Set file position
MLI_GET_MARK    equ $CF         ; Get file position
MLI_SET_EOF     equ $D0         ; Set end of file
MLI_GET_EOF     equ $D1         ; Get end of file
MLI_SET_BUF     equ $D2         ; Set file buffer

; System Calls
MLI_GET_TIME    equ $82         ; Get date/time
MLI_ALLOC_INT   equ $40         ; Allocate interrupt
MLI_DEALLOC_INT equ $41         ; Deallocate interrupt
MLI_QUIT        equ $65         ; Quit to ProDOS

;-----------------------------------------------------------
; Error Codes
;-----------------------------------------------------------

ERR_NONE        equ $00         ; No error
ERR_BAD_CALL    equ $01         ; Bad system call number
ERR_BAD_COUNT   equ $04         ; Bad parameter count
ERR_INT_TBL_FUL equ $25         ; Interrupt table full
ERR_IO_ERROR    equ $27         ; I/O error
ERR_NO_DEVICE   equ $28         ; No device connected
ERR_WRITE_PROT  equ $2B         ; Disk write protected
ERR_DISK_SWITCH equ $2E         ; Disk switched
ERR_BAD_PATH    equ $40         ; Invalid pathname syntax
ERR_PATH_NF     equ $44         ; Path not found
ERR_VOL_NF      equ $45         ; Volume not found
ERR_FILE_NF     equ $46         ; File not found
ERR_DUP_NAME    equ $47         ; Duplicate filename
ERR_DISK_FULL   equ $48         ; Volume full
ERR_DIR_FULL    equ $49         ; Directory full
ERR_INCOMPAT    equ $4A         ; Incompatible file format
ERR_BAD_STORAGE equ $4B         ; Unsupported storage type
ERR_EOF         equ $4C         ; End of file
ERR_POS_RANGE   equ $4D         ; Position out of range
ERR_ACCESS      equ $4E         ; Access error
ERR_FILE_OPEN   equ $50         ; File is open
ERR_DIR_COUNT   equ $51         ; Directory count error
ERR_NOT_PRODOS  equ $52         ; Not a ProDOS disk
ERR_BAD_PARAM   equ $53         ; Invalid parameter
ERR_VCB_FULL    equ $55         ; Volume Control Block table full
ERR_BAD_BUF     equ $56         ; Bad buffer address
ERR_DUP_VOL     equ $57         ; Duplicate volume
ERR_BAD_BITMAP  equ $5A         ; Bit map disk address invalid

;-----------------------------------------------------------
; File Types
;-----------------------------------------------------------

FT_TYPELESS     equ $00         ; Typeless file
FT_BAD          equ $01         ; Bad blocks file
FT_TXT          equ $04         ; ASCII text file
FT_BIN          equ $06         ; Binary file
FT_DIR          equ $0F         ; Directory
FT_ADB          equ $19         ; AppleWorks database
FT_AWP          equ $1A         ; AppleWorks word processor
FT_ASP          equ $1B         ; AppleWorks spreadsheet
FT_SYS          equ $FF         ; ProDOS system file
FT_S16          equ $B3         ; GS/OS application
FT_BAS          equ $FC         ; Applesoft BASIC program
FT_VAR          equ $FD         ; Applesoft variables
FT_REL          equ $FE         ; Relocatable code

;-----------------------------------------------------------
; Access Flags
;-----------------------------------------------------------

ACCESS_READ     equ $01         ; Read enabled
ACCESS_WRITE    equ $02         ; Write enabled
ACCESS_BACKUP   equ $20         ; Needs backup (set when modified)
ACCESS_RENAME   equ $40         ; Rename enabled
ACCESS_DESTROY  equ $80         ; Destroy enabled
ACCESS_DEFAULT  equ $C3         ; Read/write/rename/destroy

;-----------------------------------------------------------
; Storage Types
;-----------------------------------------------------------

STORAGE_DELETED equ $00         ; Deleted entry
STORAGE_SEED    equ $01         ; Seedling (1 block)
STORAGE_SAPLING equ $02         ; Sapling (2-256 blocks)
STORAGE_TREE    equ $03         ; Tree (257+ blocks)
STORAGE_SUBDIR  equ $0D         ; Subdirectory
STORAGE_VOLDIR  equ $0F         ; Volume directory

;-----------------------------------------------------------
; _MLI - Generic MLI call
;
; INPUT:
;   &call = MLI call number
;   &parms = parameter block address
;
; OUTPUT:
;   Carry = clear on success, set on error
;   A = error code (if error)
;-----------------------------------------------------------
        MACRO
&lab    _MLI &call,&parms
&lab    jsr MLI
        DC.B &call
        DC.W &parms
        MEND

;-----------------------------------------------------------
; _MLI_Create - Create file or directory
;
; INPUT:
;   &parms = CREATE parameter block
;
; Parameter block (7 bytes):
;   +0: param_count (7)
;   +1: pathname (word - pointer)
;   +3: access (byte)
;   +4: file_type (byte)
;   +5: aux_type (word)
;   +7: storage_type (byte)
;   +8: create_date (word)
;   +10: create_time (word)
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Create &parms
&lab    _MLI MLI_CREATE,&parms
        MEND

;-----------------------------------------------------------
; _MLI_Destroy - Delete file or directory
;
; INPUT:
;   &parms = DESTROY parameter block
;
; Parameter block (1 byte):
;   +0: param_count (1)
;   +1: pathname (word - pointer)
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Destroy &parms
&lab    _MLI MLI_DESTROY,&parms
        MEND

;-----------------------------------------------------------
; _MLI_Rename - Rename file or directory
;
; INPUT:
;   &parms = RENAME parameter block
;
; Parameter block (2 words):
;   +0: param_count (2)
;   +1: pathname (word - pointer to old name)
;   +3: new_pathname (word - pointer to new name)
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Rename &parms
&lab    _MLI MLI_RENAME,&parms
        MEND

;-----------------------------------------------------------
; _MLI_GetInfo - Get file information
;
; INPUT:
;   &parms = GET_FILE_INFO parameter block
;
; Parameter block (10 bytes):
;   +0: param_count ($0A)
;   +1: pathname (word - pointer)
;   +3: access (byte) - returned
;   +4: file_type (byte) - returned
;   +5: aux_type (word) - returned
;   +7: storage_type (byte) - returned
;   +8: blocks_used (word) - returned
;   +10: mod_date (word) - returned
;   +12: mod_time (word) - returned
;   +14: create_date (word) - returned
;   +16: create_time (word) - returned
;-----------------------------------------------------------
        MACRO
&lab    _MLI_GetInfo &parms
&lab    _MLI MLI_GET_INFO,&parms
        MEND

;-----------------------------------------------------------
; _MLI_SetInfo - Set file information
;
; INPUT:
;   &parms = SET_FILE_INFO parameter block
;
; Parameter block (7 bytes):
;   +0: param_count (7)
;   +1: pathname (word - pointer)
;   +3: access (byte)
;   +4: file_type (byte)
;   +5: aux_type (word)
;   +7: null_field (3 bytes - must be zero)
;   +10: mod_date (word)
;   +12: mod_time (word)
;-----------------------------------------------------------
        MACRO
&lab    _MLI_SetInfo &parms
&lab    _MLI MLI_SET_INFO,&parms
        MEND

;-----------------------------------------------------------
; _MLI_Online - Get online volume list
;
; INPUT:
;   &parms = ONLINE parameter block
;
; Parameter block (2 bytes):
;   +0: param_count (2)
;   +1: unit_num (byte) - 0 for all, or specific unit
;   +2: data_buffer (word - pointer to 256-byte buffer)
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Online &parms
&lab    _MLI MLI_ONLINE,&parms
        MEND

;-----------------------------------------------------------
; _MLI_SetPrefix - Set current directory prefix
;
; INPUT:
;   &parms = SET_PREFIX parameter block
;
; Parameter block (1 word):
;   +0: param_count (1)
;   +1: pathname (word - pointer)
;-----------------------------------------------------------
        MACRO
&lab    _MLI_SetPrefix &parms
&lab    _MLI MLI_SET_PREFIX,&parms
        MEND

;-----------------------------------------------------------
; _MLI_GetPrefix - Get current directory prefix
;
; INPUT:
;   &parms = GET_PREFIX parameter block
;
; Parameter block (1 word):
;   +0: param_count (1)
;   +1: data_buffer (word - pointer to 64-byte buffer)
;-----------------------------------------------------------
        MACRO
&lab    _MLI_GetPrefix &parms
&lab    _MLI MLI_GET_PREFIX,&parms
        MEND

;-----------------------------------------------------------
; _MLI_Open - Open file
;
; INPUT:
;   &parms = OPEN parameter block
;
; Parameter block (3 bytes):
;   +0: param_count (3)
;   +1: pathname (word - pointer)
;   +3: io_buffer (word - pointer to 1024-byte buffer)
;   +5: ref_num (byte) - returned file reference number
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Open &parms
&lab    _MLI MLI_OPEN,&parms
        MEND

;-----------------------------------------------------------
; _MLI_Read - Read from file
;
; INPUT:
;   &parms = READ parameter block
;
; Parameter block (4 bytes):
;   +0: param_count (4)
;   +1: ref_num (byte)
;   +2: data_buffer (word - pointer)
;   +4: request_count (word)
;   +6: trans_count (word) - returned bytes read
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Read &parms
&lab    _MLI MLI_READ,&parms
        MEND

;-----------------------------------------------------------
; _MLI_Write - Write to file
;
; INPUT:
;   &parms = WRITE parameter block
;
; Parameter block (4 bytes):
;   +0: param_count (4)
;   +1: ref_num (byte)
;   +2: data_buffer (word - pointer)
;   +4: request_count (word)
;   +6: trans_count (word) - returned bytes written
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Write &parms
&lab    _MLI MLI_WRITE,&parms
        MEND

;-----------------------------------------------------------
; _MLI_Close - Close file
;
; INPUT:
;   &parms = CLOSE parameter block
;
; Parameter block (1 byte):
;   +0: param_count (1)
;   +1: ref_num (byte) - 0 to close all files
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Close &parms
&lab    _MLI MLI_CLOSE,&parms
        MEND

;-----------------------------------------------------------
; _MLI_Flush - Flush file buffer
;
; INPUT:
;   &parms = FLUSH parameter block
;
; Parameter block (1 byte):
;   +0: param_count (1)
;   +1: ref_num (byte) - 0 to flush all files
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Flush &parms
&lab    _MLI MLI_FLUSH,&parms
        MEND

;-----------------------------------------------------------
; _MLI_SetMark - Set file position
;
; INPUT:
;   &parms = SET_MARK parameter block
;
; Parameter block (2 bytes + 3-byte position):
;   +0: param_count (2)
;   +1: ref_num (byte)
;   +2: position (3 bytes)
;-----------------------------------------------------------
        MACRO
&lab    _MLI_SetMark &parms
&lab    _MLI MLI_SET_MARK,&parms
        MEND

;-----------------------------------------------------------
; _MLI_GetMark - Get file position
;
; INPUT:
;   &parms = GET_MARK parameter block
;
; Parameter block (2 bytes):
;   +0: param_count (2)
;   +1: ref_num (byte)
;   +2: position (3 bytes) - returned
;-----------------------------------------------------------
        MACRO
&lab    _MLI_GetMark &parms
&lab    _MLI MLI_GET_MARK,&parms
        MEND

;-----------------------------------------------------------
; _MLI_SetEOF - Set end of file
;
; INPUT:
;   &parms = SET_EOF parameter block
;
; Parameter block:
;   +0: param_count (2)
;   +1: ref_num (byte)
;   +2: eof (3 bytes)
;-----------------------------------------------------------
        MACRO
&lab    _MLI_SetEOF &parms
&lab    _MLI MLI_SET_EOF,&parms
        MEND

;-----------------------------------------------------------
; _MLI_GetEOF - Get end of file
;
; INPUT:
;   &parms = GET_EOF parameter block
;
; Parameter block:
;   +0: param_count (2)
;   +1: ref_num (byte)
;   +2: eof (3 bytes) - returned
;-----------------------------------------------------------
        MACRO
&lab    _MLI_GetEOF &parms
&lab    _MLI MLI_GET_EOF,&parms
        MEND

;-----------------------------------------------------------
; _MLI_Newline - Set newline mode
;
; INPUT:
;   &parms = NEWLINE parameter block
;
; Parameter block:
;   +0: param_count (3)
;   +1: ref_num (byte)
;   +2: enable_mask (byte) - $7F for CR, $00 to disable
;   +3: newline_char (byte) - $0D for CR
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Newline &parms
&lab    _MLI MLI_NEWLINE,&parms
        MEND

;-----------------------------------------------------------
; _MLI_GetTime - Get current date/time
;
; No parameter block needed. Date/time returned in:
;   $BF90-$BF93 (DATELO, DATEHI, TIMELO, TIMEHI)
;-----------------------------------------------------------
        MACRO
&lab    _MLI_GetTime
&lab    jsr MLI
        DC.B MLI_GET_TIME
        DC.W 0
        MEND

;-----------------------------------------------------------
; _MLI_Quit - Quit to ProDOS
;
; INPUT:
;   &parms = QUIT parameter block
;
; Parameter block:
;   +0: param_count (4)
;   +1: quit_type (byte) - 0 for normal
;   +2: reserved (word) - 0
;   +4: reserved (byte) - 0
;   +5: reserved (word) - 0
;-----------------------------------------------------------
        MACRO
&lab    _MLI_Quit &parms
&lab    _MLI MLI_QUIT,&parms
        MEND

;-----------------------------------------------------------
; Parameter Block Templates
;-----------------------------------------------------------

;-----------------------------------------------------------
; _DefOpenParms - Define OPEN parameter block
;
; INPUT:
;   &name = label for parameter block
;   &path = pathname address
;   &buf = I/O buffer address (1024 bytes)
;-----------------------------------------------------------
        MACRO
&name   _DefOpenParms &path,&buf
&name   DC.B 3                  ; param_count
        DC.W &path              ; pathname
        DC.W &buf               ; io_buffer
        DC.B 0                  ; ref_num (returned)
        MEND

;-----------------------------------------------------------
; _DefReadParms - Define READ parameter block
;
; INPUT:
;   &name = label for parameter block
;   &refnum = file reference number
;   &buf = data buffer address
;   &count = request count
;-----------------------------------------------------------
        MACRO
&name   _DefReadParms &refnum,&buf,&count
&name   DC.B 4                  ; param_count
        DC.B &refnum            ; ref_num
        DC.W &buf               ; data_buffer
        DC.W &count             ; request_count
        DC.W 0                  ; trans_count (returned)
        MEND

;-----------------------------------------------------------
; _DefWriteParms - Define WRITE parameter block
;
; INPUT:
;   &name = label for parameter block
;   &refnum = file reference number
;   &buf = data buffer address
;   &count = request count
;-----------------------------------------------------------
        MACRO
&name   _DefWriteParms &refnum,&buf,&count
&name   DC.B 4                  ; param_count
        DC.B &refnum            ; ref_num
        DC.W &buf               ; data_buffer
        DC.W &count             ; request_count
        DC.W 0                  ; trans_count (returned)
        MEND

;-----------------------------------------------------------
; _DefCloseParms - Define CLOSE parameter block
;
; INPUT:
;   &name = label for parameter block
;   &refnum = file reference number (0 = close all)
;-----------------------------------------------------------
        MACRO
&name   _DefCloseParms &refnum
&name   DC.B 1                  ; param_count
        DC.B &refnum            ; ref_num
        MEND

;-----------------------------------------------------------
; _DefQuitParms - Define QUIT parameter block
;-----------------------------------------------------------
        MACRO
&name   _DefQuitParms
&name   DC.B 4                  ; param_count
        DC.B 0                  ; quit_type
        DC.W 0                  ; reserved
        DC.B 0                  ; reserved
        DC.W 0                  ; reserved
        MEND

