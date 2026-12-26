# prim.hi.cdef_default_message_stub — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.cdef_default_message_stub`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.hi.cdef_default_message_stub - CANONICAL SPEC (the CDEF default-arm: collapse the unimplemented standard messages to one no-op)

**CANONICAL PRIMITIVE:** prim.hi.cdef_default_message_stub
**TAGS:** {level: hi-behavior, form: spec-only}  DOMAIN: hi/

> Owned-redrawn distillation of the GS/OS 6.0.1 Installer ThermoDialProc CDEF's Default block. The forward-stub pattern by which a custom control definition procedure implements only the messages it specializes and collapses ALL other standard Control-Manager messages into one shared no-op default. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The Control Manager invokes a CDEF with a message code over a STANDARD message set (Draw, CalculateRect, Test, Init, Dispose, Post, Thumb, Drag, AutoTrack, NewValue, SetParams, Move, RecordSize, ...). A custom control:

1. SPECIALIZES the few messages it cares about (here: Draw [paint the thermometer], NewValue [grow/shrink the indicator], RecordSize [report its record size]).
2. ROUTES every OTHER standard message - CalculateRect, TestControl, InitControl, DisposeControl, PostControl, ThumbControl, DragControl, AutoTrack, SetParams, MoveControl - to ONE shared Default entry that simply returns 0 (no-op / 'take the default action'). The Default block uses multiple ENTRY labels all falling through to a single 'stz retValue / rts'.

This is forward-compat by construction: the standard CDEF message protocol is the Apple HI convention; a control that does not specialize a message must still ACCEPT it and return the benign default, so the Control Manager's protocol holds for every control uniformly. Adding a new specialization later only moves a message out of the Default arm.

## DATA MODEL

- the message dispatch table (tOperation): one entry per message code, the unimplemented ones pointing at the Default ENTRY labels.
- retValue (the long result the CDEF returns); the Default sets it to 0.

## INVARIANTS

- EVERY standard message is handled (specialized or defaulted) - a CDEF never leaves a protocol message unanswered.
- the Default arm is a pure no-op returning 0 ('take the Control Manager's default action') - it must not mutate control state (a state-inert default, the look-only-safe property).
- specializing a new message is ADDITIVE (move its table entry off Default); the protocol surface is unchanged.
- the Default arm is SHARED (one body, many ENTRY points) - the unimplemented set is explicit + greppable.

## EVIDENCE

Subroutines.asm ThermoDialProc: the tOperation table (DrawControl/CalculateRect/TestControl/.../RecordSize); the Default Proc with ENTRY CalculateRect/TestControl/InitControl/DisposeControl/PostControl/ThumbControl/DragControl/AutoTrack/SetParams/MoveControl all falling through to 'stz retValue / stz retValue+2 / rts'; the in-source comment 'The following Routines are not really used. In most cases the default action is taken. They are included for completeness.'

## PROVENANCE

GS/OS 6.0.1 Installer ThermoDialProc - Ron Lichty / Jay Schaffer (the custom progress CDEF). (C) Apple 1987-1993. occ.1. Owned-redrawn; no Apple code copied. FORWARD-STUB: the unimplemented standard CDEF messages encode the Apple HI CDEF message-protocol convention (Lisa/Mac/II/GS shared HI), case-by-case Apple-HI-general (the standard control protocol), DATE 1987-1993, AUTHOR Lichty/Schaffer.

## IMPL (LAYER 2) - ON DEMAND

spec-only: the specialize-few / default-the-rest CDEF shape is frozen. A skinned CDEF instantiates it as {specialize Draw(0) for the skin, default/tail-forward all other messages} - a drawCntl(0)-only bridge IS this pattern with tail-forward instead of no-op.
