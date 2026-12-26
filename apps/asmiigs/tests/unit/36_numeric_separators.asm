* Test underscore separators in numeric literals
* Rosetta v2.1.0 extension

        ORG $2000

* Hexadecimal with underscores
hex1    EQU $1234_5678              ; Same as $12345678
hex2    EQU $FF_FF                  ; Same as $FFFF
hex3    EQU $12_34                  ; Same as $1234

* Binary with underscores
bin1    EQU %1010_1010              ; Same as %10101010 = $AA
bin2    EQU %1111_0000_1111_0000    ; Same as $F0F0
bin3    EQU %0000_0001              ; Same as 1

* Decimal with underscores
dec1    EQU 1_000                   ; Same as 1000
dec2    EQU 1_000_000               ; Same as 1000000
dec3    EQU 65_535                  ; Same as 65535 = $FFFF

* Use in code
        LDA #$FF_00 & $FF           ; High byte mask
        LDX #%0000_1111             ; Low nibble = $0F

* Verify values match
chk1    EQU $1234 = $12_34          ; Should be 1 (true)
chk2    EQU %10101010 = %1010_1010  ; Should be 1 (true)
chk3    EQU 1000 = 1_000            ; Should be 1 (true)

        RTS

        END
