* R5 regression: DS.W with an absurd count must be REJECTED, not silently
* truncated by a count*2 uint32 wrap.  $40000000 words = 2 GiB; pre-fix the
* word/long DS/DCB variants had no count>0x1000000 guard and multiplied with no
* overflow check, so this either grew the segment toward 2 GiB or (with a count
* whose *2 wraps) reserved a wrong/zero amount.  Post-fix: hard error.
        MACHINE 65816
buf     DS.W    $40000000
        END
