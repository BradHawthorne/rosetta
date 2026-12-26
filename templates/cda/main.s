;-----------------------------------------------------------------------------
; Classic Desk Accessory Template ($B9 CDA) -- install in */SYSTEM/DESK.ACCS
;
; The file's first segment starts with the CDA header (Toolbox Reference,
; Desk Manager; docs/api/toolbox/DESK_MANAGER.md):
;   a Pascal string (the name in the Control-Open-Apple-Escape menu),
;   then the long address of the main routine, then of the shutdown routine.
; Both are called with JSL and return with RTL.  The main routine runs with
; the text screen up; this one makes no assumption about the processor mode
; it is entered in -- it saves it, runs native 16-bit, and restores it.
; Toolbox calls use the generated stdlib/toolbox macros
; (_Call a1,...,aN[,dest]; "#expr" = constant/address, else the stored value).
;
; Build:  ./build.sh   (linkiigs main.omf -o cda.out -t CDA)
;-----------------------------------------------------------------------------

        INCLUDE 'stdlib/toolbox/text.macros.asm'

CDA     START
        dc      i1'11'
        dc      c'Rosetta CDA'
        dc      i4'Main'
        dc      i4'ShutDown'

Main    anop
        php                             ; caller's P (register widths)
        clc
        xce                             ; native; carry := caller's E bit
        php                             ; keep it
        rep     #$30
        longa   on
        longi   on
        phb
        phk
        plb

        _WriteCString #Msg
        _ReadChar #0,Key                ; wait for a key, no echo

        plb
        plp                             ; carry := caller's E bit
        xce                             ; back to the caller's mode
        plp
        rtl

ShutDown anop                           ; nothing to release
        rtl

Key     ds      2
Msg     dc      i1'$0C'                 ; clear the screen
        dc      c'Hello from a Rosetta CDA (templates/cda/main.s)'
        dc      i1'$0D,$0D'
        dc      c'Press a key to return.'
        dc      i1'0'
        END
