; test_toolbox_calls.s - Tests toolbox call patterns
; Exercises: _ToolCall macro expansion, inline tool dispatch

ToolTest     PROC
            clc
            xce
            rep  #$30
            LONGA ON
            LONGI ON

; QuickDraw II calls
            pea  $0000          ; space for result
            pea  $0004          ; QDVersion
            ldx  #$0904         ; QuickDraw II
            jsl  $E10000        ; GS/OS toolbox dispatch

; Memory Manager calls
            pea  $0000
            pea  $0000          ; space for handle
            pea  $0100          ; size high
            pea  $0000          ; size low
            pea  $C000          ; attributes (locked, fixed)
            pea  $0000          ; userID (0 = current)
            ldx  #$0902         ; NewHandle
            jsl  $E10000

; Misc Tool calls
            pea  $0000
            ldx  #$0603         ; GetTick (Misc Tools)
            jsl  $E10000
            pla                 ; tick count

; Event Manager
            pea  $0000          ; space for event
            pea  $0000
            pea  $FFFF          ; eventMask
            ldx  #$0A06         ; GetNextEvent
            jsl  $E10000

            sec
            xce
            rtl
            ENDP

            END
