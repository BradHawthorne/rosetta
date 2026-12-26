# prim.io.event_stream_filter — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.event_stream_filter`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.event_stream_filter`  {level: structural, form: spec-only}  DOMAIN: io/

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** To interpose on the system event stream (claim some events for yourself,
hide them from the host app) WITHOUT replacing the Event Manager, overlay the toolbox dispatch table for the
Event toolset with a private call-table that owns ONLY the event-fetch entry points and forwards everything
else. Install: (1) build a private FPT-shaped call-table sized to the toolset's call count, all entries 0
except the two fetch calls — `GetNextEvent` ($0A) and `EventAvail` ($0B) — set to your own handlers (minus-1
biased for the RTL-dispatch convention); (2) for each owned call, FIRST fetch the REAL routine's address with
`GetFuncPtr` and save it; (3) `SetTSPtr` the private table over the toolset (0-slots inherit the floor — the
additive-overlay rule). Each owned handler: run a PRE-PROCESS pass (peek the OS event with `OSEventAvail`,
hit-test it against your region, and if it is yours, CONSUME it with `GetOSEvent` and CLEAR its bits from the
CALLER'S OWN event-mask parameter on the stack) — so the real fetch the handler then tail-forwards to never
returns the claimed event to the host. A reentrancy flag (`skipPreProcess`) guards the pre-process (it itself
calls event routines) and a global disable flag (`noMouseTrap`) lets the owner temporarily bypass.

**DATA MODEL.** A private call-table (count word + N long handler slots, 0 = delegate). Two owned calls
(GetNextEvent, EventAvail) — BOTH are required (some apps poll only EventAvail; the bug-fix note proves it).
The caller's event-mask is an in/out param on the stack the handler MUTATES (clears mDown/mUp) to suppress.
Per-owned-call: a saved real-routine vector (from GetFuncPtr) the handler tail-forwards to.

**INVARIANTS.**
- Hook the WHOLE event front door (GetNextEvent AND EventAvail), not just GetNextEvent — else apps that poll
  only EventAvail bypass the filter (`improvement: bugfix-encoded`, BRC# 54694/75614, the Medley case).
- The overlay is ADDITIVE: only the 2 owned slots are non-zero; all other Event-Mgr calls delegate to the floor
  (the `fpt_overlay` 0-slot-inherits rule). Removal restores the original vectors (saved at install).
- Suppression is by clearing bits in the CALLER's mask param, not by dropping the event silently — the real
  fetch still runs, it just can't see the masked classes. Consumption (GetOSEvent) and masking are paired.
- The pre-process is reentrancy-guarded (it calls OSEventAvail/GetOSEvent which could re-enter the patch).
- A disable flag must allow the owner to bypass its own trap (when it puts up its own modal About/alert).

**EVIDENCE.** `Mouse.a` `EMCallTable` (28 longs, count first, only `EMGetNextEvent`/`EMEventAvail` filled),
`InstallPatch` (`_GetFuncPtr` GetNextEvent/EventAvail → save; set EMGetNextEvent/EMEventAvail to `__GetNextEvent-1`/
`__EventAvail-1`; `_SetTSPtr` toolset 0 #$06). `__GetNextEvent`/`__EventAvail` (skipPreProcess|noMouseTrap guard;
`jsl EventPreProcess`; on carry `and #~(mDownMask+mUpMask)` into `eventMask,s`; tail-forward via the saved
GetNextEventPtr/EventAvailPtr). `EventPreProcess` (`_OSEventAvail mDown+mUp` peek; CheckWindoid; the result drives
the suppress). `KillMouseEvent` (`_GetOSEvent` consume). `RemovePatch` restores + `_SetTSPtr`s back.
`DisableMouseTrap`/`EnableMouseTrap` (the noMouseTrap bypass).

**PROVENANCE.** GS/OS 6.0.1 Video Keyboard `Mouse.a` `InstallPatch`/`__GetNextEvent`/`__EventAvail`/
`EventPreProcess` — Don J. Brady, Apple 1989-92. occ. 1.

## PROVENANCE
GS/OS 6.0.1 aug.videokeyboard (owned-redrawn, no Apple code copied). occ. 1.
