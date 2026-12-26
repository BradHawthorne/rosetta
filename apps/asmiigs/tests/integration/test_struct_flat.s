; Test STRUCT/FIELD with FLAT mode
        MACHINE 65816
        LONGA   ON
        LONGI   ON

; FLAT mode — field names are unqualified
        STRUCT PCB, FLAT
        FIELD p_status,   1
        FIELD p_bank,     1
        FIELD p_tty,      1
        FIELD p_flags,    1
        FIELD p_pid,      2
        FIELD p_ppid,     2
        FIELD p_wait,     2
        ENDSTRUCT

; Verify offsets
        STATIC_ASSERT p_status == 0, "p_status should be 0"
        STATIC_ASSERT p_bank == 1, "p_bank should be 1"
        STATIC_ASSERT p_pid == 4, "p_pid should be 4"
        STATIC_ASSERT p_wait == 8, "p_wait should be 8"
        STATIC_ASSERT PCB_SIZE == 10, "PCB_SIZE should be 10"

; Normal (qualified) mode
        STRUCT Point
        FIELD x, 2
        FIELD y, 2
        ENDSTRUCT

; Verify qualified names
        STATIC_ASSERT Point_x == 0, "Point_x should be 0"
        STATIC_ASSERT Point_y == 2, "Point_y should be 2"
        STATIC_ASSERT Point_SIZE == 4, "Point_SIZE should be 4"

        END
