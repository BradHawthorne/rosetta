; exec_minimal.s — Iteration 7 bridge fixture for lib65816 sim
;
; Simplest possible asmiigs-produced OMF that can be loaded and
; executed by the sim.  No external refs, no relocations — just
; literal addresses and immediate data so seg->data is executable
; as-is.  Writes $BEEF to $4000 and stops.
;
; Assembled via CMake by the lib65816 test setup (asmiigs target
; dependency) and loaded at runtime by test_exec_omf_bridge.

        LONGA   ON
        LONGI   ON

test    START

        LDA     #$BEEF
        STA     $4000
        STP

        END
