        longa on
        include 'record_shared_header.inc'
modA    proc
        lda   IOREC.ioBase
        lda   IOREC.ioLen
        lda   #IOREC.ioEnd
        rtl
        endp
        end
