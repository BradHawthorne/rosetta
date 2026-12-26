# prim.hi.autorepeat_spin_track — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.autorepeat_spin_track`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Press-and-hold tracking for a spin/repeat button: fire the value-change once on first press, then auto-repeat on a timed cadence while held, with in/out hilite hysteresis -- the autoTrack body of a spinner control.

## ALGORITHM
Given the pressed arrow's part-code: build the test rect for that arrow. Loop: WaitMouseUp (button still down?) -- if released, redraw arrows inactive and exit. GetMouse + PtInRect against the arrow rect. IN: use a high-bit flag (drawn_flag, set via tsb / cleared via trb) for in/out edge detection. On the FIRST in-frame (flag was clear): draw the arrow hilited, GetTick, set timeout_tick = now + repeat_delay (25 ticks), and FIRE the value change (change_value with command = partcode - part_up). On SUBSEQUENT in-frames: GetTick; if now >= timeout_tick, FIRE again and set timeout_tick = now + repeat_period (6 ticks); else just loop. OUT (flag was set, now outside): redraw arrows inactive (suppress repeats while the mouse is off the arrow) and keep looping. So: one immediate action on press, then a slow initial delay, then a faster steady repeat, and repeats pause whenever the pointer leaves the hot rect.

## DATA MODEL
drawn_flag (high bit = currently-hilited/in), now_tick/timeout_tick (GetTick longs), icon_ref (which hilite icon). repeat_delay=25 ticks (initial), repeat_period=6 ticks (steady). command = part_up->0 (inc) / part_down->1 (dec). GetTick $2503, WaitMouseUp $0F06, GetMouse $0C06, PtInRect $4F04.

## INVARIANTS
- FIRE-ON-PRESS THEN DELAY THEN REPEAT: exactly one action on first-down, then nothing until repeat_delay elapses, then one action every repeat_period -- the canonical accelerating-but-here-fixed two-phase auto-repeat. [channel: output (action timing)]
- REPEAT PAUSES WHEN POINTER LEAVES THE HOT RECT: moving off the arrow (trb edge) redraws it inactive and stops firing; moving back re-arms. [channel: output (no action while out)]
- HILITE TRACKS IN/OUT VIA A SINGLE FLAG BIT: tsb/trb on drawn_flag's high bit gives clean enter/leave edges without a separate state machine. [channel: side-effect (arrow hilite)]
- TICKS NOT BUSY-COUNT: the cadence is measured against GetTick (real time), not loop iterations, so repeat rate is machine-speed-independent. [channel: output (timing)]

## IMPROVEMENT
none

## EVIDENCE
time.date.ctl autoTrack: set_arrow_rect; @loop WaitMouseUp; GetMouse + pt_in_rect; @in tsb drawn_flag #$8000 (beq @first_down); @first_down draw hilite icon, GetTick + #repeat_delay -> timeout_tick, @change_value; @timeout GetTick + #repeat_period; @change_value (ctlParam - part_up -> command, change_value); @out trb drawn_flag -> draw inactive; @done draw inactive. repeat_delay equ 25 / repeat_period equ 6.

## PROVENANCE
Monte Benaresh (ArchiverGS custom control), 1989. (C) Apple 1989. occ. 1 (NEW; the timed press-and-hold auto-repeat spinner track; distinct from the latching sticky_toggle_track).
