; Test BANKADDR() expression function
        MACHINE 65816
        LONGA   ON
        LONGI   ON

KERN_DATA EQU $03
p_status  EQU $00
p_pid     EQU $04

; Test 1: Basic BANKADDR with & prefix
        lda >BANKADDR(KERN_DATA, p_status),x   ; should be $030000
        lda >&BANKADDR(KERN_DATA, p_pid),x      ; should be $030004

; Test 2: Literal values
        lda >BANKADDR($E0, $C000)               ; should be $E0C000

; Test 3: Bank 0 passthrough
        lda BANKADDR(0, $1234)                   ; should be $001234

; Test 4: Arithmetic after BANKADDR
        lda >BANKADDR(KERN_DATA, p_status)+2,x   ; should be $030002

        END
