* R5 regression: DCB.L with an absurd count must be REJECTED (mirrors the plain
* DCB guard the word/long variants previously lacked).  $40000000 longs = 4 GiB.
        MACHINE 65816
        DCB.L   $40000000,$DEADBEEF
        END
