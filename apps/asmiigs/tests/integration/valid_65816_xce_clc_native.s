        MACHINE 65816
        LONGA   ON
        LONGI   ON

        CLC
        XCE
        LDA     #$1234
        ASSERT  * = $0005

        END
