; crt0.s - C/Pascal Runtime Startup for Apple IIgs
;
; Provides the program entry point for compiled C and Pascal programs.
; Linked first so _start is the entry point of the output binary.
;
; Sequence:
;   1. Ensure 65816 native mode with 16-bit registers
;   2. Initialize Text Tools for console I/O
;   3. Initialize SANE (Standard Apple Numerics Environment) for FP math
;   4. Call main() (C) or the Pascal program body
;   5. Shut down SANE
;   6. Issue GS/OS QuitGS to return to launcher
;
; Full runtime calling contract: docs/design/RUNTIME_ABI.md
;
; WHAT THIS FILE ESTABLISHES, AND WHAT IT DOES NOT
;
;   Establishes:  E=0 (native mode), M=0 and X=0 (16-bit A/X/Y), DBR = the
;                 program bank (PHK/PLB, ledger RT-04), DP=$0000, Text Tools
;                 started, SANE started on a bank-$00 direct page allocated
;                 from the Memory Manager (ledger LOOPA-01), and a QuitGS
;                 exit path.  The program may be loaded in ANY bank.
;
;   Still bank-$00-dependent in rt.s (ledger RT-04 (b)): the routines that
;   repoint D at a private label with `LDA #_label / TCD` -- the direct
;   page is always in bank $00, so that works only for a bank-$00 image.
;   The SANE operand pointers (RT-04 (c)) carry $00:DBR since LOOPA-01.
;   libcg emits `PEA $0000 / PLB / PLB` for __saveds callbacks
;   (libs/libcg/src/gen.c), not for ordinary functions.
;
;   Does NOT keep DP=$0000 in force.  Every compiled function's prologue
;   does TSC / TCD (libs/libcg/src/gen.c:238-249), so DP is the current
;   stack frame from the first call onward.  See the correction below.
;
; Assemble with: asmiigs crt0.s -o crt0.omf

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

_start  START
        IMPORT main

; Ensure native 65816 mode, 16-bit A and X/Y
        CLC
        XCE                     ; Switch to native mode
        REP #$30                ; M=0 X=0 (16-bit A, 16-bit X/Y)

; Establish DBR = the program bank.  Ledger RT-04.
;
; There was no PHK/PLB anywhere in this file, so the data bank register on
; entry to main() was whatever the GS/OS launcher happened to leave -- while
; rt.s addresses ALL of its private scratch absolutely (DBR-relative), pushes
; `PEA $0000` as the bank of every SANE operand pointer, reaches its direct
; page with `LDA #_label / TCD` (bank $00), and indirects ~CALLIND through
; `JML [abs]` (bank $00).  The runtime therefore REQUIRED bank-$00 residency
; and DBR=$00 and neither was set here nor checked anywhere.  libcg emits
; `PEA $0000 / PLB / PLB` only for __saveds callbacks, not ordinary functions.
        PHK
        PLB

; Normalize Direct Page to $0000.  The GS/OS launcher does not guarantee
; DP on entry, so this establishes a known value for the program body.
;
; CORRECTION (ledger RT-02 / DOC-01).  This comment previously claimed that
; forcing DP=$0000 here "defends" the twelve rt.s helpers that dereference
; an absolute private label with `LDA [_priv]` / `STA [_priv],Y`.  IT DOES
; NOT, AND IT COULD NOT, for two independent reasons:
;
;   1. With DP=$0000 those helpers read a pointer out of ZERO PAGE, at
;      `label & $FF`.  They still never read the intended `_priv`.  Setting
;      DP to any particular value cannot fix an operand that names the
;      wrong storage; only rewriting the operand can.
;
;   2. It is moot regardless.  Every compiled function's prologue executes
;      TSC / TCD (libs/libcg/src/gen.c:238-249), so by the time any runtime
;      helper is called, DP is the CALLER'S STACK FRAME.  The value set
;      here has been overwritten before the first JSL into rt.s.
;
; The real fix is the guarded PHD / LDA #_x / TCD / [<0] / PLD pattern,
; already used by ~NEW, ~malloc, ~BLKMOV, ~SCMP, ~strlen, ~strcmp, ~strcpy,
; ~memcpy, ~memset, ~CONCAT, ~COPY, ~POS, ~INSERT, ~DELETE, ~MOVELEFT,
; ~MOVERIGHT, ~SET* and ~WriteString.  APPLIED 2026-08-29 to the remaining
; twelve -- ~ReadChar, ~ReadInt, ~ReadLong, ~ReadString, ~ASSIGN, ~RESET,
; ~REWRITE, ~CLOSE, ~FEOF, ~FEOLN and the file paths of ~OutputChar and
; ~InputChar -- so rt.s now assembles with ZERO such operands (35 before).
; The durable enforcement is ledger ASM-02: the assembler rejects `[expr]`
; on a relocatable symbol instead of silently truncating it.
;
; The two instructions below are retained: a known DP=$0000 at entry is
; harmless and is what the program body is written against.
        LDA #$0000
        TCD

; Initialize Text Tool Set for console I/O
; TextStartUp: tool $0C, function $02 => dispatch $020C
        LDX #$020C
        JSL $E10000

; Initialize SANE for floating-point math
; SANEStartUp: tool $0A, function $02 => dispatch $020A
;
; History.  RT-04 (2026-08-29) found this called with nothing pushed, and fixed
; it from docs/api/toolbox/SANE.md, which lists a user-ID word AND a direct-page
; word, with the page reserved statically in this image (`PEA _sanedp`).  Both
; halves were wrong, and ledger LOOPA-01 (closed-loop audit A06) corrects them:
;
;   1. SANEStartUp takes ONE word, the direct page.  Apple's SaneStartup
;      (GSOS_6.0.1_source/GSToolbox/SANE/sane.asm) reads `lda ZPToUse,s`,
;      ZPToUse = 7, and leaves through oEndCall2, which removes two bytes.  The
;      extra user-ID word stayed on the stack for the life of the program.
;
;   2. A direct page is ALWAYS in bank $00.  `PEA _sanedp` pushes the label's
;      low 16 bits, so SANE got $00:(_sanedp & $FFFF) -- this program's page
;      only if the program was loaded in bank $00, which GS/OS never promises.
;      Loaded in bank $04 (as the audit's program was), SANE kept its state in
;      256 bytes of bank $00 that belong to someone else.
;
; So the page now comes from the Memory Manager, the way GS/OS itself gets an
; application's direct page (GQuit alloc_user_zp): MMStartUp for this
; program's user ID, then NewHandle(256, ID, $C015, $00000000) --
;   $8000 locked + $4000 fixed: it never moves or purges while SANE uses it;
;   $0010 no bank cross, $0004 page-aligned, $0001 fixed bank, with the
;   location's bank $00: a direct page.
; The block belongs to the user ID, so QuitGS releases it.  If the allocation
; fails there is no way to run float code correctly, so it is fatal
; (SysFailMgr with the Memory Manager's error) rather than silent.
        PHA                     ; result space: user ID
        LDX #$0202              ; MMStartUp
        JSL $E10000
        PLA                     ; A = this program's user ID
        PEA $0000               ; result space: handle (4 bytes)
        PEA $0000
        PEA $0000               ; block size, high word
        PEA $0100               ; block size, low word: 256 bytes
        PHA                     ; user ID
        PEA $C015               ; locked|fixed|no-cross|page|fixed-bank
        PEA $0000               ; location: bank $00
        PEA $0000
        LDX #$0902              ; NewHandle
        JSL $E10000
        BCS _nodp
        TSC                     ; dereference the handle on top of the stack:
        TCD                     ;   D = S, so [1] is the master pointer
        LDA [1]                 ; A = the block's address (bank $00)
        TAY
        PLA                     ; drop the handle
        PLA
        LDA #$0000              ; D back to $0000
        TCD
        PHY                     ; SANEStartUp's one parameter: the direct page
        LDX #$020A
        JSL $E10000

; Call main()
        JSL main

; Shut down SANE before exit
; SANEShutDown: tool $0A, function $03 => dispatch $030A
        PHA                     ; save return value from main
        LDX #$030A
        JSL $E10000
        PLA                     ; restore return value (ignored by QuitGS)

; Clean exit: GS/OS QuitGS
; Inline GS/OS call convention: JSL $E100A8, inline pCount + parms
        JSL $E100A8             ; GS/OS dispatch (inline)
        DC  I2'$2029'           ; QuitGS call number
        DC  I4'_qparms'         ; pointer to parameter block

; Should never reach here
        BRK $FF

; NewHandle for SANE's direct page failed (A = the Memory Manager error, the
; 4-byte result space still on the stack).  SysFailMgr does not return.
_nodp   PHA                     ; error code
        PEA $0000               ; message: NIL = the standard one
        PEA $0000
        LDX #$1503              ; SysFailMgr
        JSL $E10000
        BRK $FF

_qparms ANOP
        DC  I2'2'               ; pCount = 2
        DC  I4'0'               ; pathname = NULL (return to launcher)
        DC  I2'0'               ; flags = 0

        ENDP

        END
