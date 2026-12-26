; Regression: STATIC_ASSERT message splitter must find the top-level comma,
; not fall for the last quote. The previous strrchr('"') implementation
; broke when the condition contained its own quoted string (e.g. via
; &STRLEN).  With the depth-aware splitter the following assembles cleanly.

NAME     EQU   'X'                 ; name is a single-char literal
SIZE     EQU   42

         STATIC_ASSERT SIZE == 42, "size must stay at 42"
         STATIC_ASSERT &STRLEN("hello, world") == 12, "strlen off by comma"
         STATIC_ASSERT (1 == 1), "message with \"escaped\" quotes"

         END
