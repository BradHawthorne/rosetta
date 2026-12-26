        ORG $0200

        TEST "assert_fail"
        LDA #$01
        ASSERT A == #$00
        STP
        ENDTEST

        TESTRUN "testiigs_results_fail.txt"
