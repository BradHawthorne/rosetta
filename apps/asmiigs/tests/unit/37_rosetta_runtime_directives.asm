        ORG $0200

        DEBUG_SYMBOLS ROSETTA "rosetta_directives.json"

        TEST "basic_pass"
        LDA #$00
        STP
        ENDTEST

        TEST "assert_pass"
        LDA #$42
        ASSERT A == #$42
        STP
        ENDTEST

        TIMING_START "loop"
        NOP
        NOP
        TIMING_END "loop"

        EMULATE VERIFY,TRACE,CYCLES,A=$0042
        LDA #$42
        NOP
        EMULATE_END

        TESTRUN "testiigs_results.txt"
