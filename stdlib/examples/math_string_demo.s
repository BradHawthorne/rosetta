;-----------------------------------------------------------
; math_string_demo.s - Math and String Macros Demonstration
;
; Shows how to use the Rosetta math16.macros.asm and
; string.macros.asm libraries.
;
; To assemble:
;   asmiigs math_string_demo.s -o math_string_demo.omf -I ../
;-----------------------------------------------------------

        MACHINE 65816
        LONGA   ON
        LONGI   ON

;-----------------------------------------------------------
; Include math and string macros
;-----------------------------------------------------------
        INCLUDE 'math/math16.macros.asm'
        INCLUDE 'string/string.macros.asm'
        INCLUDE 'util/util.macros.asm'

;-----------------------------------------------------------
; Demonstration Code
;-----------------------------------------------------------

        PROC    Demo

Start   ENTRY
        _Native16

;===========================================================
; MATH OPERATIONS
;===========================================================

;-----------------------------------------------------------
; Basic Math
;-----------------------------------------------------------
        ; Negate a value
        lda Number1
        _Negate16               ; A = -A (two's complement)
        sta NegResult

        ; Absolute value
        lda Number2
        _Abs16                  ; A = |A|
        sta AbsResult

        ; Minimum of two values
        lda Number1
        _Min16 Number2          ; A = min(A, Number2)
        sta MinResult

        ; Maximum of two values
        lda Number1
        _Max16 Number2          ; A = max(A, Number2)
        sta MaxResult

;-----------------------------------------------------------
; Arithmetic
;-----------------------------------------------------------
        ; Increment 16-bit memory value
        _Inc16 Counter

        ; Decrement 16-bit memory value
        _Dec16 Counter

        ; Add memory to memory
        _Add16Mem Value1,Value2,SumResult

        ; Subtract memory from memory
        _Sub16Mem Value1,Value2,DiffResult

;-----------------------------------------------------------
; Multiplication and Division
;-----------------------------------------------------------
        ; Multiply A by 8-bit value (result in A:X)
        lda #100
        _Mul16x8 #25            ; A:X = 100 * 25 = 2500

        ; Fast power-of-2 multiply (shift left)
        lda Number1
        _Mul2                   ; A = A * 2
        _Mul4                   ; A = A * 4
        _Mul8                   ; A = A * 8

        ; Fast power-of-2 divide (shift right)
        lda Number1
        _Div2                   ; A = A / 2
        _Div4                   ; A = A / 4

        ; Full division: A / divisor, result in A, remainder in X
        lda #1000
        _Div16 #7               ; A = 142, X = 6 (remainder)
        sta QuotResult
        stx RemResult

;-----------------------------------------------------------
; Range Operations
;-----------------------------------------------------------
        ; Clamp value to range
        lda TestValue
        _Clamp16 #10,#100       ; Clamp A to [10, 100]
        sta ClampResult

        ; Swap two memory locations
        _Swap16 Value1,Value2

        ; Sign extend 8-bit to 16-bit
        lda #$FF                ; -1 as signed byte
        _SignExtend8to16        ; A = $FFFF (-1 as word)

;===========================================================
; STRING OPERATIONS
;===========================================================

;-----------------------------------------------------------
; String Length
;-----------------------------------------------------------
        ; Get C-string length (null-terminated)
        _StrLen CString
        sta CStrLen             ; Length in A

        ; Get Pascal string length (length-prefixed)
        _PStrLen PString
        sta PStrLen             ; Length in A

;-----------------------------------------------------------
; String Copy
;-----------------------------------------------------------
        ; Copy C-string
        _StrCpy CString,DestBuf

;-----------------------------------------------------------
; String Concatenation
;-----------------------------------------------------------
        ; Concatenate strings
        _StrCpy Str1,CatBuf     ; First copy Str1
        _StrCat Str2,CatBuf     ; Then append Str2

;-----------------------------------------------------------
; String Comparison
;-----------------------------------------------------------
        ; Compare two strings
        _StrCmp CString,CString2
        beq StringsEqual
        bcc String1Less
        ; String1 > String2
        bra CmpDone
String1Less
        ; String1 < String2
        bra CmpDone
StringsEqual
        ; Strings are equal
CmpDone

;-----------------------------------------------------------
; Character Search
;-----------------------------------------------------------
        ; Find character in string
        _StrChr CString,#'l'    ; Find 'l' in string
        bcc CharNotFound
        ; A = offset of character found
        sta CharPos
CharNotFound

;-----------------------------------------------------------
; Character Classification
;-----------------------------------------------------------
        ; Test if character is a digit
        lda #'5'
        _IsDigit
        beq NotDigit
        ; It's a digit (0-9)
NotDigit

        ; Test if character is alphabetic
        lda #'X'
        _IsAlpha
        beq NotAlpha
        ; It's a letter (A-Z or a-z)
NotAlpha

        ; Test if character is whitespace
        lda #' '
        _IsSpace
        beq NotSpace
        ; It's whitespace (space, tab, CR, LF)
NotSpace

;-----------------------------------------------------------
; Case Conversion
;-----------------------------------------------------------
        ; Convert to uppercase
        lda #'a'
        _ToUpper                ; A = 'A'
        sta UpperChar

        ; Convert to lowercase
        lda #'Z'
        _ToLower                ; A = 'z'
        sta LowerChar

;-----------------------------------------------------------
; Hex Conversion
;-----------------------------------------------------------
        ; Convert hex digit to value
        lda #'B'                ; Hex digit
        _HexToNibble            ; A = 11
        sta NibbleVal

        ; Convert value to hex digit
        lda #14                 ; Value 0-15
        _NibbleToHex            ; A = 'E'
        sta HexChar

;-----------------------------------------------------------
; Done
;-----------------------------------------------------------
        rtl

;-----------------------------------------------------------
; Data
;-----------------------------------------------------------

; Math data
Number1         dc i2'-500'
Number2         dc i2'1234'
Counter         dc i2'100'
Value1          dc i2'50'
Value2          dc i2'30'
TestValue       dc i2'150'

; Math results
NegResult       ds 2
AbsResult       ds 2
MinResult       ds 2
MaxResult       ds 2
SumResult       ds 2
DiffResult      ds 2
QuotResult      ds 2
RemResult       ds 2
ClampResult     ds 2

; String data
CString         dc c'Hello, World!',i1'0'   ; Null-terminated
CString2        dc c'Hello, IIgs!',i1'0'
PString         dc i1'13',c'Pascal String'  ; Length-prefixed
Str1            dc c'Hello, ',i1'0'
Str2            dc c'World!',i1'0'

; String results
CStrLen         ds 2
PStrLen         ds 2
DestBuf         ds 64
CatBuf          ds 128
CharPos         ds 2
UpperChar       ds 2
LowerChar       ds 2
NibbleVal       ds 2
HexChar         ds 2

        ENDP

        END
