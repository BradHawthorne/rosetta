* Test &STRLEN(string) function
* Rosetta v2.1.0 extension

        ORG $2000

* Basic string length tests
len1    EQU &STRLEN('Hello')        ; Should be 5
len2    EQU &STRLEN("World")        ; Should be 5
len3    EQU &STRLEN('')             ; Should be 0 (empty)
len4    EQU &STRLEN('A')            ; Should be 1

* Longer strings
len5    EQU &STRLEN('This is a test string')  ; Should be 21

* Use in code generation
        LDX #&STRLEN('Test')        ; Load 4 into X

* Use in data allocation
buffer  DS &STRLEN('Hello')+1       ; Reserve 6 bytes (5 + null)

        RTS

        END
