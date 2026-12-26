;-----------------------------------------------------------------------------
; User Tool Set Template ($BA TOL)
;
; Install as */SYSTEM/TOOLS/TOOLnnn (nnn = the tool set number in decimal) and
; load with LoadOneTool(nnn, minVersion).  The file's first segment starts
; with the function pointer table (Toolbox Reference, Tool Locator;
; docs/api/toolbox/TOOL_LOCATOR.md):
;   +$00 long: number of functions + 1
;   +$04 long per function: its entry address MINUS 1 (the dispatcher reaches
;        it with RTL), functions 1 (BootInit), 2 (StartUp), 3 (ShutDown),
;        4 (Version), 5 (Reset), 6 (Status), 7, 8 (reserved), 9 ... (yours).
; A function is entered in native 16-bit mode with two return addresses on
; the stack (1-3 and 4-6), so its parameters and result space start at 7,S.
; It removes its own parameters, returns its error code in A with carry set
; on error, and returns with RTL.
;
; Build:  ./build.sh   (linkiigs main.omf -o tool.out -t TOL)
;-----------------------------------------------------------------------------

Tool    START
        dc      i4'(FPTEnd-FPT)/4+1'
FPT     dc      i4'ToolBoot-1'          ; 1 BootInit
        dc      i4'ToolStartUp-1'       ; 2 StartUp
        dc      i4'ToolShutDown-1'      ; 3 ShutDown
        dc      i4'ToolVersion-1'       ; 4 Version  -> word
        dc      i4'ToolReset-1'         ; 5 Reset
        dc      i4'ToolStatus-1'        ; 6 Status   -> word
        dc      i4'ToolReserved-1'      ; 7 reserved
        dc      i4'ToolReserved-1'      ; 8 reserved
        dc      i4'MyFunc-1'            ; 9 MyFunc() -> word
FPTEnd  anop

ToolBoot     anop
ToolStartUp  anop
ToolShutDown anop
ToolReset    anop
        lda     #0                      ; no error
        clc
        rtl

ToolVersion anop                        ; result word at 7,S
        lda     #$0100                  ; version 1.0
        sta     7,s
        lda     #0
        clc
        rtl

ToolStatus anop
        lda     #1                      ; active
        sta     7,s
        lda     #0
        clc
        rtl

ToolReserved anop
        lda     #$0002                  ; toolbox error: function not implemented
        sec
        rtl

MyFunc  anop                            ; MyFunc() -> word: replace with yours
        lda     #$5253                  ; 'RS'
        sta     7,s
        lda     #0
        clc
        rtl
        END
