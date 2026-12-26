*=======================================================================
* Test 29: Nested WHILE/ENDWHILE Loops
* Tests nested structured assembly WHILE loops
*=======================================================================

        LONGA   OFF
        LONGI   OFF

*-----------------------------------------------------------------------
* Test 1: Nested WHILE loops
*-----------------------------------------------------------------------
outer   SETA    2
        WHILE   outer>0
inner   SETA    3
        WHILE   inner>0
        NOP                     ; Should generate 2*3 = 6 NOPs
inner   SETA    inner-1
        ENDWHILE
outer   SETA    outer-1
        ENDWHILE

*-----------------------------------------------------------------------
* Test 2: WHILE inside IF
*-----------------------------------------------------------------------
        IF      1
i       SETA    2
        WHILE   i>0
        INX                     ; Should generate 2 INX
i       SETA    i-1
        ENDWHILE
        ENDIF

*-----------------------------------------------------------------------
* Test 3: IF inside WHILE
*-----------------------------------------------------------------------
j       SETA    4
        WHILE   j>0
        IF      j>2
        DEY                     ; j=4,3: 2 DEY
        ELSE
        DEX                     ; j=2,1: 2 DEX
        ENDIF
j       SETA    j-1
        ENDWHILE

        END
