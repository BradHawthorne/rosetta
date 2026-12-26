; === Optimization Hints Report ===
; Total hints: 1
; Estimated savings: 3 cycles/bytes

; Address   Type              Priority  Savings  Description
; ---------------------------------------------------------------
; $00002D   REDUNDANT_LOAD    MEDIUM    3        Redundant LDA: same value loaded at $000024
; === Stack Frame Analysis ===
; Functions analyzed: 3

; Function at $000040 - $000062
;   Frame size: 10 bytes
;   Locals: 8, Params: 0, Saved: 2
;   Uses frame pointer: yes
;   Leaf function: yes
;   Prologue: 6 instrs, Epilogue: 0 instrs

;   Stack slots:
;   Offset  Size  Type       Name
;   ------  ----  ---------  ----
;      +0      2  SAVED_REG  saved_D

; Function at $000041 - $000062
;   Frame size: 8 bytes
;   Locals: 8, Params: 0, Saved: 0
;   Uses frame pointer: yes
;   Leaf function: yes
;   Prologue: 5 instrs, Epilogue: 0 instrs

; Function at $00005B - $000062
;   Frame size: 0 bytes
;   Locals: 0, Params: 0, Saved: 0
;   Uses frame pointer: no
;   Leaf function: yes
;   Prologue: 1 instrs, Epilogue: 0 instrs


; Call Site Analysis Report
; =========================
; Total call sites: 2
;   JSR calls:      2
;   JSL calls:      0
;   Toolbox calls:  0
;
; Parameter Statistics:
;   Register params: 3
;   Stack params:    3
;
; Calling Convention Analysis:
;   Predominantly short calls (JSR/RTS)
;
; Call Sites (first 20):
;   $00003B: JSR $000047 params: A X Y stack +2 more
;   $000101: JSR $000000

; === Stack Frame Analysis (Sprint 5.3) ===
; Functions with frames: 2

; Function $000000: none
;   Frame: 0 bytes, Locals: 0, Params: 0
;   Leaf: no, DP-relative: no

; Function $000047: custom
;   Frame: 0 bytes, Locals: 0, Params: 0
;   Leaf: no, DP-relative: yes


; === Liveness Analysis Summary (Sprint 5.4) ===
; Functions analyzed: 2
; Functions with register params: 1
; Functions with register returns: 2
; Total dead stores detected: 11 (in 2 functions)
;
; Function Details:
;   $000000: returns(AXY) [9 dead]
;   $000047: params(XY) returns(AXY) [2 dead]

; Function Signature Report
; =========================
; Functions analyzed:    2
;   Leaf functions:      0
;   Interrupt handlers:  0
;   Stack params:        0
;   Register params:     2
;
; Function Signatures:
;   Entry     End       Conv       Return   Frame  Flags
;   -------   -------   --------   ------   -----  -----
;   $000000   $000047   register   A:X         0   
;   $000047   $000138   register   A:X         0   J
;     Proto: uint32_t func_000047(uint16_t param_X, uint16_t param_Y);
;
; Flags: L=Leaf, J=JSL/RTL, I=Interrupt, F=FrameSetup

; Constant Propagation Analysis
; =============================
; Constants found: 22
; Loads with known value: 15
; Branches resolved: 0
; Compares resolved: 0
; Memory constants tracked: 4
;
; Final register state:
;   A: unknown
;   X: unknown
;   Y: unknown
;   S: [$0100-$01FF]
;   DP: undefined
;   DBR: undefined
;   PBR: undefined
;   P: undefined
;
; Memory constants (first 20):
;   $0000FF = $1234 (dp)
;   $000001 = $CAFE (dp)
;   $000003 = $BEEF (dp)
;   $00010D = $0000 (abs)

; ============================================================================
; TYPE INFERENCE REPORT
; ============================================================================
;
; Entries analyzed: 22
; Bytes typed:      7
; Words typed:      4
; Pointers typed:   0
; Arrays typed:     7
; Structs typed:    9
;
; Inferred Types:
;   Address   Type       Conf   R    W   Flags  Name
;   -------   --------   ----   ---  --- -----  ----
;   $0000A0   ARRAY      75%     1    0 I      arr_00A0 [elem=1]
;   $000068   ARRAY      75%     1    0 I      arr_0068 [elem=1]
;   $0000FB   BYTE       50%     2    0        byte_00FB
;   $00FF85   ARRAY      75%     1    0 I      arr_FF85 [elem=1]
;   $000000   STRUCT     70%     0    0        struct_0000 {size=171}
;   $000001   BYTE       70%     3    1 P      byte_0001
;   $000003   BYTE       50%     1    1        byte_0003
;   $00010F   ARRAY      80%     0    2 I      arr_010F [elem=1]
;   $00011F   ARRAY      75%     1    0 I      arr_011F [elem=1]
;   $00012F   ARRAY      75%     0    1 I      arr_012F [elem=1]
;   $00010D   WORD       90%     4    3        word_010D
;   $000100   STRUCT     80%     0    0        struct_0100 {size=10}
;   $000105   WORD       50%     2    0        word_0105
;   $000103   WORD       50%     2    0        word_0103
;   $000034   ARRAY      75%     1    0 I      arr_0034 [elem=1]

; ============================================================================
; SWITCH/CASE DETECTION REPORT
; ============================================================================
;
; Switches found:   0
;   Jump tables:    0
;   CMP chains:     0
;   Computed:       0
; Total cases:      0
; Max cases/switch: 0
;

; Cross-Reference Report
; ======================
; Total references: 23
;   Calls: 2  Jumps: 0  Branches: 13  Data: 8
;
; Target Address  Type     From Address
; -------------- -------- --------------
; $000000         CALL     $000101
;
; $000011         BRANCH   $00006D
;
; $000047         CALL     $00003B
;
; $00006A         BRANCH   $00003E
;
; $000083         BRANCH   $0000AE
; $000083         BRANCH   $0000A2
; $000083         BRANCH   $00008A
;
; $000099         BRANCH   $000096
;
; $0000EA         BRANCH   $0000DB
;
; $0000F0         BRANCH   $0000E5
;
; $0000F2         BRANCH   $0000E9
; $0000F2         BRANCH   $0000E3
; $0000F2         BRANCH   $0000E7
;
; $0000FA         BRANCH   $0000F1
;
; $0000FF         BRANCH   $0000FD
;
; $000101         WRITE    $000033
; $000101         WRITE    $00002A
;
; $000103         READ     $0000EB
; $000103         READ     $0000DD
;
; $00010B         WRITE    $000081
;
; $00010D         READ     $0000B0
; $00010D         WRITE    $0000C8
; $00010D         READ     $0000CB

; Stack Depth Analysis Report
; ===========================
; Entry depth: 0
; Current depth: -128
; Min depth: -128 (locals space: 128 bytes)
; Max depth: 0
;
; Stack Operations:
;   Push: 6  Pull: 5
;   JSR/JSL: 2  RTS/RTL: 2
;
; WARNING: Stack imbalance detected at $000062
;   Entry depth: 0, Return depth: -128
;
; Inferred Local Variables:
;   Stack frame size: 128 bytes
;   Offsets: S+$01 through S+$80
; Disassembly generated by DeAsmIIgs v2.0.0
; Source: tests/test_util_demo.omf
; Base address: $000000
; Size: 312 bytes
; Analysis: 0 functions, 2 call sites, 2 liveness, stack: +0 max

        ; Emulation mode

Demo         PROC

; FUNC $000000: register -> A:X []
; Liveness: returns(A,X,Y) [9 dead stores]
; LUMA: prologue_native
            clc                 
            xce                 
; LUMA: prologue_16bit
            rep  #$30           
            LONGA ON
            LONGI ON
            lda  #$1234         
            ldx  #$5678         
            ldy  #$9ABC         
; LUMA: stack_save_regs
            pha                 
            phx                  ; [SP-1]
            phy                  ; [SP-2]
            lda  #$0000          ; [SP-2]
            ldx  #$0000          ; [SP-5]
            ldy  #$0000          ; [SP-8]
; LUMA: stack_restore_regs
            ply                  ; [SP-11]
            plx                  ; [SP-10]
            pla                  ; [SP-9]
; LUMA: stack_push_imm16
            pea  !$0034          ; [SP-11]
; LUMA: stack_push_imm16
            pea  $5678           ; [SP-13]
            pla                  ; [SP-12]
            plx                  ; [SP-11]
            lda  $FB             ; [SP-11]
            ldx  $FD             ; [SP-11]
            sta  $FF             ; [SP-11]
            stx  $0101           ; [SP-11]
            lda  $FB             ; [OPT] REDUNDANT_LOAD: Redundant LDA: same value loaded at $000024 ; [SP-11]
            sta  $FF             ; [SP-11]
            lda  $FD             ; [SP-11]
            sta  $0101           ; [SP-11]
            stz  $FF             ; [SP-11]
            stz  $0101           ; [SP-11]
            jsr  !L_000047       ; Call $000047(A, X, Y, 3 stack)
            bra  L_00006A        ; [SP-13]
; Function prologue (PHD; TSC)
L_000040    phd                  ; [SP-14]
; Stack frame: 8 bytes
            tsc                  ; [SP-14]
            sec                  ; [SP-14]
            sbc  #$0008          ; [SP-14]
            tcs                  ; [SP-17]

; FUNC $000047: register -> A:X [J]
; Proto: uint32_t func_000047(uint16_t param_X, uint16_t param_Y);
; Frame: custom
; Liveness: params(X,Y) returns(A,X,Y) [2 dead stores]
; LUMA: bank_set_dp
L_000047    tcd                  ; [SP-17]
            lda  #$CAFE          ; SLOTEXP_$2FE - Slot expansion ROM offset $2FE {Slot}
            sta  $01             ; [SP-17]
            lda  #$BEEF          ; [SP-17]
            sta  $03             ; [SP-17]
            lda  $01             ; [SP-17]
            clc                  ; [SP-17]
            adc  $03             ; [SP-17]
            sta  $05             ; [SP-17]
            tdc                  ; [SP-17]
            tcs                  ; [SP-17]
            tsc                  ; [SP-17]
            clc                  ; [SP-17]
            adc  #$0008          ; [SP-17]
; Function epilogue (TCS; PLD)
            tcs                  ; [SP-20]
            pld                  ; [SP-19]
; LUMA: epilogue_rts
            rts                  ; [SP-17]

; --- Data region ---
            HEX     E220A942 C220A9
; --- End data region (7 bytes) ---

L_00006A    wdm  #$42            ; [SP-17]
            sep  #$10            ; [SP-17]
            LONGI OFF
            ldx  #$FF            ; [SP-17]
            rep  #$10            ; [SP-17]
            LONGI ON
            ldx  #$FFFF          ; [SP-17]
; LUMA: prologue_native
            clc                  ; [SP-17]
            xce                  ; [SP-17]
            LONGA OFF
            LONGI OFF
; LUMA: prologue_16bit
            rep  #$30            ; [SP-17]
            ldx  #$00            ; [SP-17]
            brk  #$E0            ; [SP-20]

; --- Data region ---
            HEX     0A00B00B 8E0B01E8 A20500EA CAD0F7A9
; LUMA: int_brk
            HEX     0000A00F 00990F01 881001A9 AA00A00F
; LUMA: int_brk
            HEX     00990F01 8810DFA0 0F00B91F
; --- End data region (44 bytes) ---

L_0000A9    ora  ($99,X)         ; [SP-36]
            and  >$108801        ; [SP-36]
            cmp  ($AD,S),Y       ; [SP-36]
            ora  $0901           ; [SP-36]
            php                  ; [SP-36]
; LUMA: int_brk
            brk  #$8D            ; [SP-39]

; --- Data region ---
            HEX     0D01AD0D 01297FFF 8D0D01AD 0D014901
; LUMA: int_brk
            HEX     008D0D01 AD0D0129 1000F009 8007AD05
            HEX     01CD0901 D00DAD03 01CD0701 F00D9009
            HEX     80098007 AD03010D 0501F007 6B
; LUMA: int_disable
; --- End data region (61 bytes) ---

L_0000F4    sei                  ; [SP-39]
            lsr  $34,X           ; [SP-39]
            ora  ($00)           ; [SP-39]
            brk  #$00            ; [SP-42]

; --- Data region ---
            HEX     00001000 00002000 00000000 00000000
            HEX     00000000 00000000 00000000 00000000
            HEX     00000000 00000000 00000000 00000000
            HEX     00000000 00000000 00000000 00
            ENDP
