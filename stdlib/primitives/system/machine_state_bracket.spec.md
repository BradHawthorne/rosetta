# prim.system.machine_state_bracket — CANONICAL SPEC (the full machine-state save/restore around a modal sub-environment)

**CANONICAL PRIMITIVE:** `prim.system.machine_state_bracket`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Desk Manager CDA SaveAll/RestAll. Owned-redrawn.
> A heavyweight modal context-switch: before running a sub-environment that may clobber the entire machine
> (a CDA: text screens, ZP, mouse, video softswitches, I/O globals), SNAPSHOT all of it to a fixed scratch
> bank, force a known config, run, then RESTORE every field exactly. The revert-hygiene sibling of the
> Event Mgr's restore-pre-init-state. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

SaveAll captures, into a dedicated 4.5K scratch region in bank E0, EVERY piece of state a screen-owning modal accessory could disturb, in a fixed order: (1) the memory state register; (2) the interrupt state + the active IRQ vectors (for semi-reentrant DA interrupts); (3) the four 80-column text screens (main/aux, bank 0 + bank E0) + ZP + stack (via blockmove/mvn); (4) the mouse mode + clamp values (special-cased per mouse card); (5) the video softswitches (80col, newvideo, text/mix/page2/hires/altchar, c3rom); (6) the cursor; (7) the I/O output device + output globals + input device + input globals (GetOutputDevice/GetOutGlobals/...). It then FORCES a known config (40/80-col text, internal slot 3, standard I/O device, inverse off). RestAll replays the snapshot in REVERSE-dependency order (interrupts, screens, ZP, mouse, cursor, DP, video softswitches each restored by their saved sense, I/O device+globals, memory state, the 40/80 + volume BRAM re-read), and exits with the saved processor state.

The save region is a FIXED memory map (each field a known E0 address), not a dynamic save area — so the snapshot is just a sequence of stores/mvns to constant locations, and the restore is the mirror.

## DATA MODEL

- the E0 scratch map: text screens at E0/0C00..1BFF, ZP+stack at E0/1C00, the desk-mgr globals page at E0/1D00 (intstatus, svstatereg, col80sv, clamp saves, newvidsv, txt/mix/page2/hires/altchar sv, cursorsave, oldoutdev/oldoutglob/oldindev/oldinglob, ...) — all fixed equates.
- the per-mouse-card mmode/clamp save (FDB vs //e card special-case).

## INVARIANTS

- save and restore are EXACT MIRRORS in reverse-dependency order — a field restored before its dependency (e.g. memory state) corrupts the others.
- the snapshot lives at FIXED scratch addresses (a known memory map) — the save is a sequence of constant-target stores, re-entrant only to the depth the map allows (one level; nested CDAs are prevented by the busy/NotAgain flags, not by this bracket).
- video softswitches are restored BY THEIR SAVED SENSE (each `bmi`/`bpl` picks set-vs-clear) — restoring a soft switch to the wrong sense flips the display.
- mouse state is special-cased per card (the mmode high-bit-uninitialised bug forced a zero-mmode-before-save fix, 3-Jun-87) — a fragile field that must be normalized before capture.
- the bracket forces a KNOWN config between save and the sub-environment (so the CDA starts from a defined screen/IO state regardless of the app's) and restores the app's exactly on exit (additive-never-subtractive on the machine state).

## EVIDENCE

CDACalls.asm saveall: zeroes mmode (the 3-Jun-87 fix), saves intstatus + the int vectors via mvn, svscreen (the four text-screen mvns), ZP+stack mvn, svmousstate (clamp save, per-card), the video softswitch saves, GetOutputDevice/GetOutGlobals/GetInputDevice/GetInGlobals, then forces 40/80 + slot-3 + the standard device. restall: the reverse-order replay with the per-field saved-sense restore + the BRAM 40/80 + volume re-read. The Desk.Equates.asm 'Part 2' E0 storage map lists every fixed save address.

## PROVENANCE

GS/OS 6.0.1 Desk Manager CDACalls.asm — John Worthington + Steven Glass (SaveAll/RestAll, the mmode fix 3-Jun-87). (C) Apple 1985-1991. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the {fixed-scratch-map snapshot, force-known-config, exact-mirror-reverse-order restore} context-switch. Any takeover that enters a screen-owning modal sub-environment and must then restore the host exactly reuses this discipline (revert-hygiene-critical).
