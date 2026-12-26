;-----------------------------------------------------------
; rosetta.macros.asm - Rosetta Standard Library Master Include
;
; Include this file to get access to all standard library macros.
;
; USAGE:
;   INCLUDE 'rosetta.macros.asm'
;
; Or include individual modules:
;   INCLUDE 'toolbox/memory.macros.asm'
;   INCLUDE 'math/math16.macros.asm'
;   etc.
;-----------------------------------------------------------

;-----------------------------------------------------------
; Utility Macros (always useful)
;-----------------------------------------------------------
        INCLUDE 'util/util.macros.asm'
        INCLUDE 'util/datastructs.macros.asm'

;-----------------------------------------------------------
; Math Macros
;-----------------------------------------------------------
        INCLUDE 'math/math16.macros.asm'
        INCLUDE 'math/fixed16.macros.asm'
        INCLUDE 'math/trig.macros.asm'
        INCLUDE 'math/random.macros.asm'
        INCLUDE 'math/vector2d.macros.asm'

;-----------------------------------------------------------
; String Macros
;-----------------------------------------------------------
        INCLUDE 'string/string.macros.asm'
        INCLUDE 'string/strconv.macros.asm'

;-----------------------------------------------------------
; Debug Macros (conditional on DEBUG flag)
;-----------------------------------------------------------
        INCLUDE 'debug/debug.macros.asm'
        INCLUDE 'debug/overlay.macros.asm'

;-----------------------------------------------------------
; Toolbox Macros
;-----------------------------------------------------------
        INCLUDE 'toolbox/memory.macros.asm'
        INCLUDE 'toolbox/quickdraw.macros.asm'
        INCLUDE 'toolbox/events.macros.asm'
        INCLUDE 'toolbox/windows.macros.asm'
        INCLUDE 'toolbox/menus.macros.asm'
        INCLUDE 'toolbox/control.macros.asm'
        INCLUDE 'toolbox/dialog.macros.asm'

;-----------------------------------------------------------
; GS/OS Macros
;-----------------------------------------------------------
        INCLUDE 'gsos/files.macros.asm'
        INCLUDE 'gsos/devices.macros.asm'
        INCLUDE 'gsos/system.macros.asm'
        INCLUDE 'gsos/forks.macros.asm'
        INCLUDE 'gsos/volumes.macros.asm'

;-----------------------------------------------------------
; Sound and MIDI Macros
;-----------------------------------------------------------
        INCLUDE 'toolbox/sound.macros.asm'

;-----------------------------------------------------------
; Text and Font Macros
;-----------------------------------------------------------
        INCLUDE 'toolbox/text.macros.asm'

;-----------------------------------------------------------
; List Manager Macros
;-----------------------------------------------------------
        INCLUDE 'toolbox/list.macros.asm'

;-----------------------------------------------------------
; Scrap Manager (Clipboard) Macros
;-----------------------------------------------------------
        INCLUDE 'toolbox/scrap.macros.asm'

;-----------------------------------------------------------
; Resource Manager Macros
;-----------------------------------------------------------
        INCLUDE 'toolbox/resource.macros.asm'

;-----------------------------------------------------------
; Miscellaneous Tools Macros
;-----------------------------------------------------------
        INCLUDE 'toolbox/misc.macros.asm'

;-----------------------------------------------------------
; Tool Locator Macros
;-----------------------------------------------------------
        INCLUDE 'toolbox/toollocator.macros.asm'

;-----------------------------------------------------------
; ADB (Keyboard/Mouse) Macros
;-----------------------------------------------------------
        INCLUDE 'toolbox/adb.macros.asm'

;-----------------------------------------------------------
; Print Manager Macros
;-----------------------------------------------------------
        INCLUDE 'toolbox/print.macros.asm'



;-----------------------------------------------------------
; The other generated tool-set call macros (scripts/gen_toolbox_macros.py)
;-----------------------------------------------------------
        INCLUDE 'toolbox/desk.macros.asm'
        INCLUDE 'toolbox/scheduler.macros.asm'
        INCLUDE 'toolbox/sane.macros.asm'
        INCLUDE 'toolbox/intmath.macros.asm'
        INCLUDE 'toolbox/loader.macros.asm'
        INCLUDE 'toolbox/qdaux.macros.asm'
        INCLUDE 'toolbox/lineedit.macros.asm'
        INCLUDE 'toolbox/stdfile.macros.asm'
        INCLUDE 'toolbox/font.macros.asm'
        INCLUDE 'toolbox/textedit.macros.asm'

;-----------------------------------------------------------
; Application Helpers (Startup, Shutdown, Event Loop)
;-----------------------------------------------------------
        INCLUDE 'app/app.macros.asm'

;-----------------------------------------------------------
; Hardware Access Macros
;-----------------------------------------------------------
        INCLUDE 'hardware/iigs_hw.macros.asm'
        INCLUDE 'hardware/interrupt.macros.asm'
        INCLUDE 'hardware/timing.macros.asm'
        INCLUDE 'hardware/serial.macros.asm'

;-----------------------------------------------------------
; Graphics and Game Macros
;-----------------------------------------------------------
; Graphics, game and the other higher-level libraries (graphics/, game/,
; util/recycler, util/prioqueue, util/cooldown, debug/console, debug/profile,
; math/bezier) are NOT pulled in here: they were written independently and
; several define the same record-field names with different values
; (POOL_SIZE, OBJ_FLAGS, HINT_SIZE, ...), which is an assembly error when they
; are all included together.  INCLUDE the ones a program uses directly.
; ROS-3 (2026-12-16): this umbrella must assemble -- checked by
; scripts/test_toolbox_macros.py (CTest stdlib_toolbox_macros).
;-----------------------------------------------------------
