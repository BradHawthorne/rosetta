;-----------------------------------------------------------
; localize.macros.asm - Localization System
; Part of the Rosetta Standard Library
;
; Provides multi-language support:
; - String table management
; - Language switching
; - Placeholder substitution
; - Font switching per language
;-----------------------------------------------------------

;-----------------------------------------------------------
; LANGUAGE TABLE STRUCTURE
;
; Language table is an array of string pointers:
;   +0: String 0 pointer (long)
;   +4: String 1 pointer (long)
;   ...
;
; Each language has its own table with same indices.
;-----------------------------------------------------------

; Common language IDs
LANG_ENGLISH    equ 0
LANG_FRENCH     equ 1
LANG_GERMAN     equ 2
LANG_SPANISH    equ 3
LANG_ITALIAN    equ 4
LANG_JAPANESE   equ 5
LANG_MAX        equ 6

;-----------------------------------------------------------
; LOCALIZATION MANAGER STRUCTURE
;
;   +0: Language table pointers (long * LANG_MAX)
;   +24: Current language (word)
;   +26: String count (word)
;   +28: Fallback language (word)
;   +30: Font table pointer (long)
;-----------------------------------------------------------

LOC_TABLES      equ 0           ; 4 * LANG_MAX = 24 bytes
LOC_CURRENT     equ 24
LOC_STRCOUNT    equ 26
LOC_FALLBACK    equ 28
LOC_FONTS       equ 30
LOC_SIZE        equ 34

;-----------------------------------------------------------
; _LocalizeMgrInit - Initialize localization manager
;
; INPUT:
;   &mgr = manager structure
;   &strcount = number of strings per language
;-----------------------------------------------------------
        MACRO
&lab    _LocalizeMgrInit &mgr,&strcount
&lab    ; Clear all table pointers
        ldy #0
        ldx #LOC_TABLES
@lmi_lp tya
        cpy #24                 ; 6 languages * 4 bytes
        bcs @lmi_dn
        lda #0
        sta &mgr,y
        iny
        iny
        bra @lmi_lp
@lmi_dn lda #LANG_ENGLISH
        sta &mgr+LOC_CURRENT
        lda #&strcount
        sta &mgr+LOC_STRCOUNT
        lda #LANG_ENGLISH
        sta &mgr+LOC_FALLBACK
        stz &mgr+LOC_FONTS
        stz &mgr+LOC_FONTS+2
        MEND

;-----------------------------------------------------------
; _LocalizeSetTable - Set string table for a language
;
; INPUT:
;   &mgr = manager structure
;   A = language ID
;   &table = string table pointer
;-----------------------------------------------------------
        MACRO
&lab    _LocalizeSetTable &mgr,&table
&lab    ; A = language ID
        asl a
        asl a                   ; *4 for long pointer
        tay
        lda #<&table
        sta &mgr+LOC_TABLES,y
        iny
        iny
        lda #>&table
        sta &mgr+LOC_TABLES,y
        MEND

;-----------------------------------------------------------
; _LocalizeSetLanguage - Set current language
;
; INPUT:
;   &mgr = manager structure
;   A = language ID
;-----------------------------------------------------------
        MACRO
&lab    _LocalizeSetLanguage &mgr
&lab    sta &mgr+LOC_CURRENT
        MEND

;-----------------------------------------------------------
; _LocalizeGetLanguage - Get current language
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = current language ID
;-----------------------------------------------------------
        MACRO
&lab    _LocalizeGetLanguage &mgr
&lab    lda &mgr+LOC_CURRENT
        MEND

;-----------------------------------------------------------
; _LocalizeGetString - Get localized string pointer
;
; INPUT:
;   &mgr = manager structure
;   A = string ID
;
; OUTPUT:
;   A = string pointer low word
;   X = string pointer high word
;   (Returns fallback if string not found)
;-----------------------------------------------------------
        MACRO
&lab    _LocalizeGetString &mgr
&lab    sta @lgs_id
        ; Get current language table
        lda &mgr+LOC_CURRENT
        asl a
        asl a
        tay
        lda &mgr+LOC_TABLES,y
        sta @lgs_tbl
        iny
        iny
        lda &mgr+LOC_TABLES,y
        sta @lgs_tbl+2
        ; Check if table exists
        ora @lgs_tbl
        beq @lgs_fallback
        ; Get string pointer
        lda @lgs_id
        asl a
        asl a                   ; *4 for long pointer
        tay
        lda [@lgs_tbl],y
        sta @lgs_str
        iny
        iny
        lda [@lgs_tbl],y
        sta @lgs_str+2
        ; Check if string exists
        ora @lgs_str
        bne @lgs_got
@lgs_fallback
        ; Try fallback language
        lda &mgr+LOC_FALLBACK
        cmp &mgr+LOC_CURRENT
        beq @lgs_empty          ; Already using fallback
        asl a
        asl a
        tay
        lda &mgr+LOC_TABLES,y
        sta @lgs_tbl
        iny
        iny
        lda &mgr+LOC_TABLES,y
        sta @lgs_tbl+2
        ora @lgs_tbl
        beq @lgs_empty
        ; Get from fallback
        lda @lgs_id
        asl a
        asl a
        tay
        lda [@lgs_tbl],y
        sta @lgs_str
        iny
        iny
        lda [@lgs_tbl],y
        sta @lgs_str+2
        ora @lgs_str
        bne @lgs_got
@lgs_empty
        ; Return null
        lda #0
        tax
        bra @lgs_done
@lgs_got
        ldx @lgs_str+2
        lda @lgs_str
@lgs_done
        bra @lgs_exit
@lgs_id ds 2
@lgs_tbl ds 4
@lgs_str ds 4
@lgs_exit
        MEND

;-----------------------------------------------------------
; _LocalizeNextLanguage - Cycle to next language
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = new language ID
;-----------------------------------------------------------
        MACRO
&lab    _LocalizeNextLanguage &mgr
&lab    lda &mgr+LOC_CURRENT
        inc a
        cmp #LANG_MAX
        bcc @lnl_ok
        lda #0
@lnl_ok sta &mgr+LOC_CURRENT
        MEND

;-----------------------------------------------------------
; STRING TABLE DEFINITION MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _LocaleStringTable - Begin string table for a language
;
; Usage:
;   english_strings
;   _LocaleStringTable
;-----------------------------------------------------------
        MACRO
&lab    _LocaleStringTable
&lab    ; Table is array of long pointers
        ; Use _LocaleString for each entry
        MEND

;-----------------------------------------------------------
; _LocaleString - Define a string entry
;
; INPUT:
;   &ptr = pointer/label to actual string
;-----------------------------------------------------------
        MACRO
&lab    _LocaleString &ptr
&lab    dc.l &ptr
        MEND

;-----------------------------------------------------------
; _LocaleStringEnd - End string table
;-----------------------------------------------------------
        MACRO
&lab    _LocaleStringEnd
&lab    ; Marker for end (optional)
        MEND

;-----------------------------------------------------------
; STRING ID CONSTANTS
; Define these for your game's strings
;-----------------------------------------------------------

; Common UI strings
STRID_TITLE     equ 0
STRID_START     equ 1
STRID_OPTIONS   equ 2
STRID_QUIT      equ 3
STRID_PAUSED    equ 4
STRID_GAMEOVER  equ 5
STRID_LOADING   equ 6
STRID_SAVING    equ 7
STRID_YES       equ 8
STRID_NO        equ 9
STRID_BACK      equ 10
STRID_CONTINUE  equ 11

; Settings strings
STRID_SOUND     equ 20
STRID_MUSIC     equ 21
STRID_SFX       equ 22
STRID_LANGUAGE  equ 23
STRID_CONTROLS  equ 24

;-----------------------------------------------------------
; _LocalizeHasLanguage - Check if language is available
;
; INPUT:
;   &mgr = manager structure
;   A = language ID
;
; OUTPUT:
;   Z = clear if language available
;-----------------------------------------------------------
        MACRO
&lab    _LocalizeHasLanguage &mgr
&lab    asl a
        asl a
        tay
        lda &mgr+LOC_TABLES,y
        iny
        iny
        ora &mgr+LOC_TABLES,y
        MEND

;-----------------------------------------------------------
; _LocalizeSetFallback - Set fallback language
;
; INPUT:
;   &mgr = manager structure
;   A = fallback language ID
;-----------------------------------------------------------
        MACRO
&lab    _LocalizeSetFallback &mgr
&lab    sta &mgr+LOC_FALLBACK
        MEND


