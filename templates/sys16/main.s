;-----------------------------------------------------------------------------
; System 16 Application Template ($B3 S16)
;
; A minimal GS/OS application: start the core tools, do your work, shut the
; tools down and quit with QuitGS (to the Finder if there is one, otherwise
; back to GS/OS).  Every toolbox call goes through the generated
; stdlib/toolbox call macros (scripts/gen_toolbox_macros.py):
;     _Call a1,...,aN[,dest]   "#expr" = constant/address, otherwise the value
;                              stored at the operand; dest receives the result.
; For a desktop program (QuickDraw, menus, a window, TaskMaster) start from
; stdlib/examples/minimal_app.s, which is boot-tested the same way.
;
; Build:  ./build.sh   (asmiigs main.s; linkiigs main.omf -o sys16.out -t S16)
;-----------------------------------------------------------------------------

        INCLUDE 'stdlib/toolbox/toollocator.macros.asm'
        INCLUDE 'stdlib/toolbox/memory.macros.asm'
        INCLUDE 'stdlib/toolbox/misc.macros.asm'

Main    START
        USING   Data
        phk                             ; GS/OS does not set the data bank
        plb
        rep     #$30
        longa   on
        longi   on

        _TLStartUp
        _MMStartUp UserID               ; result pulled into UserID
        _MTStartUp

        ; Your code here.

        _MTShutDown
        _DisposeAll UserID              ; free everything this program allocated
        _MMShutDown UserID
        _TLShutDown

        jsl     $E100A8                 ; QuitGS to the Finder ...
        dc      i2'$2029'
        dc      i4'QuitFinder'
        jsl     $E100A8                 ; ... or, with no Finder, back to GS/OS
        dc      i2'$2029'
        dc      i4'QuitParm'
        rtl
        END

Data    DATA
        EXPORT  UserID,QuitFinder,QuitParm,FinderPath
UserID      ds      2
QuitFinder  dc      i2'2'               ; pCount
            dc      i4'FinderPath'      ; pathname
            dc      i2'0'               ; flags
QuitParm    dc      i2'2'
            dc      i4'0'               ; NULL: back to GS/OS's launcher
            dc      i2'0'
FinderPath  dc      i2'15'
            dc      c'*/SYSTEM/FINDER'
        END
