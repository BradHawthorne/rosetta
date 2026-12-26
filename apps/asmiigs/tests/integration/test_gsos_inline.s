; test_gsos_inline.s - GS/OS inline call patterns
; Exercises: inline GS/OS dispatch, parameter blocks

GSOSTest     PROC
            clc
            xce
            rep  #$30
            LONGA ON
            LONGI ON

; GS/OS inline call pattern (JSL $E100A8)
            jsl  $E100A8        ; GS/OS inline dispatch
            dw   $2006          ; GetFileInfo
            adrl GetInfoParms   ; Parameter block pointer

; Another GS/OS call
            jsl  $E100A8
            dw   $2001          ; Create
            adrl CreateParms

; Open call
            jsl  $E100A8
            dw   $2010          ; Open
            adrl OpenParms

; Read call
            jsl  $E100A8
            dw   $2012          ; Read
            adrl ReadParms

; Close call
            jsl  $E100A8
            dw   $2014          ; Close
            adrl CloseParms

            bcs  error          ; Check for error
            bra  done

error       lda  #$FFFF         ; Error indicator
            bra  exit

done        lda  #$0000         ; Success

exit        sec
            xce
            rtl

; Parameter blocks (data)
GetInfoParms DW  $0002          ; pCount
            ADRL PathName       ; pathname
            DW   $0000          ; access

CreateParms DW   $0001          ; pCount
            ADRL PathName       ; pathname

OpenParms   DW   $0002          ; pCount
            DW   $0000          ; refNum (output)
            ADRL PathName       ; pathname

ReadParms   DW   $0004          ; pCount
            DW   $0001          ; refNum
            ADRL Buffer         ; dataBuffer
            ADRL $0100          ; requestCount
            ADRL $0000          ; transferCount (output)

CloseParms  DW   $0001          ; pCount
            DW   $0001          ; refNum

PathName    DB   8              ; length
            ASC  "TestFile"

Buffer      DS   256            ; read buffer

            ENDP

            END
