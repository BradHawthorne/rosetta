        MACHINE 65816
        LONGA   ON
        LONGI   ON

        WDM     #$32
        LDA     #$1234
        ASSERT  * = $0005

        END
