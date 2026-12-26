* Regression: INT32_MIN / -1 and INT32_MIN % -1 must not raise SIGFPE.
*
* Audit MED (asm-expr, expressions.c): the signed-overflow case
* INT32_MIN / -1 (and % -1) is undefined behaviour that raises SIGFPE
* on x86, crashing the assembler on a reachable constant expression.
* The evaluator now yields the defined 2's-complement result and keeps
* assembling.  Without the fix, assembling this file aborts with a
* floating-point exception before any OMF is produced; run_clean_assembly
* then sees a non-zero (crash) exit and FAILS.

        ORG   $2000

* $80000000 parses to INT32_MIN; `-1` is a unary minus on 1.
divmin  EQU   $80000000/-1               ; INT_MIN / -1  -> was SIGFPE
modmin  EQU   $80000000%-1               ; INT_MIN % -1  -> was SIGFPE

* Ordinary division/modulo still evaluate normally.
okdiv   EQU   $80000000/2                ; -> $C0000000
okmod   EQU   100%7                      ; -> 2

        RTS

        END
