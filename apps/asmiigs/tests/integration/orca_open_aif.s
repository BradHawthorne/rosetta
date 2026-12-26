; Ledger ASM-191.  ORCA/M and APW AIF/AGO outside a macro (open code).
;
; ORCA/M 2.0 Assembler Reference p. 343 and pp. 347-348, APW Assembler
; Reference pp. 6-20/6-21: the target is a sequence symbol, `.name` in column 1
; of a line that is otherwise a comment.  The assembler searches forward to the
; end of the source file, then backward from the line before the branch; `^name`
; searches backward only.  AIF branches when its expression is nonzero.  The
; first loop is the manual's own example (p. 348).  Before ASM-191 every AIF
; below except `C:` was ignored and each loop body assembled once.
Main     start
         lcla  &loop
&loop    seta  4
.top
         asl   A
&loop    seta  &loop-1
         aif   &loop>0,.top
&loop    seta  3
.top2
         lsr   A
&loop    seta  &loop-1
         aif   &loop,^top2
         aif   1=2,.skip
         dc    i1'1'
.skip
         aif   1=1,.skip2
         dc    i1'$EE'
.skip2
; The interface-file guard: C: of a symbol is 1 once it is defined.  The `.past`
; spelling is reused, and pass 2 replays pass 1's decisions instead of reading
; the finished symbol table, so the first GEQU wins and none is a MULTIDEF.
         aif   C:guarded,.past
guarded  gequ  $12
.past
         aif   C:guarded,.past
guarded  gequ  $FF
.past
         dc    i1'guarded'
         lcla  &n
&n       seta  2
.again
         dc    i1'&n'
&n       seta  &n-1
         aif   &n=0,.done
         ago   .again
.done
         rts
         end