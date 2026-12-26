        longa on
        include 'record_shared_header.inc'
modB    proc
        lda   IOREC.ioFlags
        lda   #IOREC.ioEnd
        rtl
        endp
        end
