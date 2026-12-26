*=======================================================================
* Test 28: WHILE/ENDWHILE Structured Loop
* Tests the structured assembly WHILE loop directive
*=======================================================================

        LONGA   OFF
        LONGI   OFF

*-----------------------------------------------------------------------
* Test 1: Simple WHILE loop with counter
*-----------------------------------------------------------------------
count   SETA    3
        WHILE   count>0
        NOP                     ; Should generate 3 NOPs
count   SETA    count-1
        ENDWHILE

*-----------------------------------------------------------------------
* Test 2: WHILE with zero iterations (false condition)
*-----------------------------------------------------------------------
val     SETA    0
        WHILE   val>0
        BRK                     ; Should NOT be assembled
val     SETA    val-1
        ENDWHILE

*-----------------------------------------------------------------------
* Test 3: WHILE inside IF
*-----------------------------------------------------------------------
        IF      1
cnt2    SETA    2
        WHILE   cnt2>0
        INX                     ; Should generate 2 INX
cnt2    SETA    cnt2-1
        ENDWHILE
        ENDIF

*-----------------------------------------------------------------------
* Test 4: WHILE with complex condition
*-----------------------------------------------------------------------
x       SETA    5
y       SETA    3
        WHILE   (x>0)&(y>0)
        DEX                     ; Should generate 3 DEX (min of x,y)
x       SETA    x-1
y       SETA    y-1
        ENDWHILE

        END
