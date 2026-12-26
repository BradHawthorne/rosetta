; c_bridge.s — thin asmiigs wrappers exposing C-callable names that
; route into the Pascal runtime (rt.s) entry points.
;
; Why: cciigs's stdlib has strlen/strcpy/malloc/etc. but no putchar
; or print_int.  Rather than baking those into rt.s, we provide
; a small bridge so the C-port of Wizardry can call them.
;
; C calling convention (cdecl-like, matches libcg's emit):
;   Caller pushes args (last-first) with PHA, then JSL.  Args remain
;   on caller's stack after return; caller cleans up.
;   Stack at entry:  SP+1..SP+3 = ret addr, SP+4+ = args.

        LONGA   ON
        LONGI   ON

;-----------------------------------------------------------------
; void putchar(int c);
;   Calls ~OutputChar with A = char.  ~OutputChar reads A, does
;   the WriteChar tool call internally, balances its own pushes.
;-----------------------------------------------------------------
putchar START
        EXPORT  putchar
        IMPORT  ~OutputChar
        LDA     4,S             ; C's arg (16-bit int)
        JSL     ~OutputChar
        RTL
        END

;-----------------------------------------------------------------
; void print_int(int n);
;   Calls ~WriteInt which expects the value at 4,S (its own frame).
;   We push the C arg again so ~WriteInt reads it as if Pascal
;   pushed it directly.
;-----------------------------------------------------------------
print_int START
        EXPORT  print_int
        IMPORT  ~WriteInt
        LDA     4,S             ; C's arg
        PHA                     ; push for ~WriteInt
        JSL     ~WriteInt       ; consumes its frame, leaves our PHA
        PLA                     ; clean up our PHA
        RTL
        END

;-----------------------------------------------------------------
; void print_ln(void);
;   Outputs a CR via ~WriteLn (which takes no args).
;-----------------------------------------------------------------
print_ln START
        EXPORT  print_ln
        IMPORT  ~WriteLn
        JSL     ~WriteLn
        RTL
        END
