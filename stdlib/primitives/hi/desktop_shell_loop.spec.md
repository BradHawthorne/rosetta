# prim.hi.desktop_shell_loop - CANONICAL SPEC (HI-leg, the desktop SHELL cooperative event loop)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED. Behavior + contract SPEC re-stated in our own words from the GS Finder.

## ROLE
The top-level interaction loop of a DESKTOP SHELL: a single, persistent, cooperative loop that owns the event stream for the life of the shell and that COEXISTS with the toolbox's other event consumers (NDAs, modal dialogs) by partitioning event handling rather than monopolizing it.

## ALGORITHM (language-neutral)
LOOP forever:
  1. PRE-EVENT FAST CHECKS - cheap per-iteration probes that must run every spin (device status for removable media, front-window-changed, pending-deselect from a prior Open, out-of-memory recharge).
  2. SET THE TASK MASK - a per-spin policy word telling the system event dispatcher (TaskMaster) WHICH standard behaviors to perform itself vs leave to the shell. The shell CLEARS the bits for the regions it handles itself (content clicks, window drag, grow) so it receives those as raw hits to manipulate its own objects, and SETS the rest (let the system handle menu-bar tracking, go-away boxes).
  3. PUMP ONE EVENT - call TaskMaster(mask) -> it returns a high-level task code (a window-part code wInContent/wInDrag/wInMenuBar/.. or a raw event in*). This is the single blocking point.
  4a. IF an event/task: DISPATCH it by code to a handler (-> prim.system.sentinel_dispatch_table) which mutates shell state, then RECONCILE the menus from the new desktop state. Record the tick of this event (for idle accounting).
  4b. IF null (no event): compute idle-ticks (now - last-event-tick) and run the DEFERRED-POLL family (-> prim.hi.deferred_poll_reconcile) - the expensive, change-gated reconciles that need not run on every event.
  5. IF a launch/quit request is pending (set by a menu Open, a TellFinder LaunchThis, or Shutdown): break the loop, run the save-everything teardown, and hand off (relaunch an app, or shutdown/restart).

## DATA MODEL
- TaskMask: a 2-word policy {systemTasks, systemTasks2} re-applied each spin (the shell may vary it - e.g. allow vs suppress drag handling).
- last-event-tick + idle-ticks: the idle clock driving the deferred polls + extension finderSaysIdle callbacks.
- a quit/launch flags word: the loop-exit + handoff selector (plain-quit / launch-app / shutdown / restart).
- allowTellFinderCalls: a 1-spin gate window (set just before pumping) telling the automation surface the shell is at a safe re-entrancy point.

## INVARIANTS
1. The loop is COOPERATIVE: it must yield enough that NDAs/system windows still run (it does not busy-spin; the TaskMaster call blocks). [channel: unchecked - liveness, behavioral]
2. The TaskMask is RE-APPLIED every spin (a handler may have changed it); a stale mask silently mis-routes clicks. [channel: side-effect (mask write each spin)]
3. Menu reconcile runs AFTER every handled event (the desktop state may have changed) AND on idle - menus must never show a state inconsistent with the selection. [channel: state-diff (menu enable bitset vs desktop-state bitset)]
4. Idle-ticks is measured from the LAST EVENT, not loop entry, so a burst of events keeps idle low. [channel: output (idle-ticks value)]
5. The deferred polls run ONLY on the null path - never interleaved with active event handling - so a reconcile cannot race a half-applied event mutation. [channel: ordering]
6. The re-entrancy gate (allowTellFinderCalls) is OPEN only across the pump, CLOSED during handling - an external automation call mid-handler returns busy, not corruption. [channel: errcode (fErrBusy)]

## EVIDENCE
Main.aii FinderEventLoop: the pre-event CheckDevice/CheckVolumeChanged/CheckFront/RechargeOOM; TaskMask = $7F3F/$001E (drag+content bits cleared); _TaskMaster with event-mask $3F6E; bne haveEvent / nullEvent split; idleTicks = when - eventTicks; the Check* fan-out on the null path; haveEvent -> HandleEvent -> CheckMenus -> record eventTicks; quit_flags -> exit -> FinderSaveAll -> RealShutdown/RealRestart/quit-to-app handoff. The allowTellFinderCalls #$FFFF-just-before-pump / stz-on-haveEvent gate.

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
