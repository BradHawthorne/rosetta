# prim.system.script_bytecode_interp - CANONICAL SPEC (manager behavior / a tiny scripting VM)

TAGS: {level: manager, form: spec-only}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A per-object STORED-PROGRAM interpreter: each animated object carries an optional SCRIPT (a small bytecode program of fixed-size items). Once per logical tick, for each active object whose program pointer is non-nil and whose per-object 'fire time' has arrived, the interpreter FETCHES the current item, ADVANCES the program counter, and DISPATCHES the item's opcode through a command table. Opcodes here: END (terminate + dispose the object), GOTO item#, MOVE-RELATIVE (dx,dy,iters,speed), MOVE-ABSOLUTE (to x,y), SET-EXCEPTION (install a handler vector), CALL-BACK (invoke an app routine).

The distinctive trait is EXCEPTION VECTORING: the script header holds a small set of exception-handler 'labels' (stage-edge / character-collision / foreground / offstage). When the engine reports a collision/edge event for the object, the interpreter -- instead of running the next sequential item -- redirects the program counter to the matching exception vector (masked by which exception classes the script armed via SET-EXCEPTION). This is structured event handling inside a linear bytecode: the program is a sequence with named interrupt entry points.

CALL-BACK is a re-entrant escape: it pushes the object number + record pointer + an optional parameter, fabricates a return frame, and JSLs an app-supplied routine; on return it RESUMES the script (runs the next item) iff the callee returned carry-set, else ends the step. So a script can hand control to native code and conditionally continue.

## DATA MODEL
- a table of program pointers, one per object slot (nil = no script).
- script header (the first item, 16 bytes): {currentLine:word, cFlags:word (armed-exception mask), 4 exception-vector slots:word, 2 user vars:word}.
- each program item = 16 bytes: {opcode:word, then opcode-specific fields (next-item / dir+iters+speed+y+x / exception-num+line / callback-addr:long + param:long)}.
- the dispatch = opcode*2 -> jsr (cmdTbl, X); the exception dispatch = exception-class -> the header vector slot.
- per-object 'fire time' = the iteration counter reaching 1 (the engine's animate step gates when the next item runs).

## INVARIANTS
- PROGRAM COUNTER IS DATA: currentLine lives in the script header and is bumped BEFORE the opcode runs, so GOTO/exception just overwrite it -- control flow is a stored word, not a CPU address.
- EXCEPTION OVERRIDES SEQUENCE: an armed-and-raised exception redirects to its vector instead of the next item; the arming mask (cFlags) gates which classes can fire, so an unarmed exception is ignored (the script runs straight).
- CALL-BACK IS CONDITIONALLY RESUMABLE: the app routine's carry decides continue-vs-stop; the interpreter restores the object context it pushed before resuming (the callee may not assume the engine's registers survive).
- FIRE IS TICK-GATED: an item runs only when the object's animate counter says it is time (decoupling script speed from frame rate); a script never busy-runs.
- END IS SELF-DISPOSING: the END opcode nils the object's program pointer AND kills the object -- a script owns its object's lifetime.
- BOUNDED + TOTAL: the opcode is masked/scaled into a fixed table; an unimplemented opcode is simply not in the table (the shipped set is END/GOTO/MoveRel/MoveAbs/SetException/CallBack; SetVar/IfVar/Kill were stubbed).

## EVIDENCE
RunAnimScripts (ToolHead): walks AnimState, per active char loads ScriptPtrs[x], checks cColFlags (collision) -> @Exception (redirect to the armed vector) else checks CIterOff==1 -> FireScriptItem. FireScriptItem: `lda [deref]` (currentLine), `inc / sta [deref]` (advance PC), `*16` to the item, copies the 16 bytes to scItemData, `lda scItemData ; asl ; jsr (cmdTbl,x)`. cmdTbl = DoScriptEnd/DoGotoItem/DoMoveRel/DoMoveAbs/DoSetException/DoCallBack. DoCallBack pushes context + `pea @CalledBack-1` + the app addr-1 and rtl's in, then `bcs NextInstruction` resumes on carry. DoSetException ORs ExceptionMasks[num] into cFlags and stores the vector. SetCharScript installs a script + zeroes its header.

## PROVENANCE
GS/OS 6.0.1 Animation Toolset Tool#037 ToolHead.aii (RunAnimScripts/FireScriptItem/cmdTbl) -- Jim Mensch (Two Guys and a Cabbage), Apple 1990. (c) Apple 1988-1993. occ. 1. Behavior understanding; no Apple code copied.
