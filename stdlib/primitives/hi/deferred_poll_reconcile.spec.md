# prim.hi.deferred_poll_reconcile - CANONICAL SPEC (HI-leg, lazy idle-time change reconcile)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED. Behavior + contract SPEC re-stated in our own words.

## ROLE
Keep derived UI state consistent with underlying state WITHOUT instrumenting every mutation, by polling cheap CHANGE SIGNALS on idle and doing the expensive reconcile only when a signal moved - the POLL dual of an explicit invalidation/notification system.

## ALGORITHM (language-neutral)
Each reconcile probe is a function run on the shell's idle path that:
  1. reads a CHEAP CHANGE SIGNAL - a timestamp (folder mod-date, last-net-time, last-pattern-time, last-scrap-count), a sequence number, or a small dirty bitset (the desktop icon/window STATE bitset);
  2. compares it to the LAST-SEEN value it cached;
  3. if UNCHANGED -> returns immediately (the cheap path that runs most spins);
  4. if CHANGED -> updates the cached value FIRST (so a re-entrant or failed reconcile won't loop), then performs the EXPENSIVE reconcile (re-read the folder, rebuild the list, redraw, re-enable menus);
  5. optionally THROTTLES - some probes carry a minimum interval (e.g. network folders re-checked at most every 30s) to bound cost on slow backings.
The menu reconcile is the canonical consumer: it diffs the current desktop STATE BITSET (which icon classes are selected: any/file/disk/document/locked/trash/.. and which window class is front) against the last-applied state and enables/disables menu items only on a delta.

## DATA MODEL
- per-probe: {lastSeenSignal, [minInterval, lastRunTime]}.
- the desktop STATE BITSET: a packed word of selection/window predicates (iconAny/iconFile/iconDisk/iconLocked/iconTrash/.. ; winTopDir/winTopTrash/winDeskTop/..) recomputed from the live object model and used as the menu-enable basis.

## INVARIANTS
1. The cheap path (signal unchanged) must be O(1)-ish - the whole point is most idle spins do nothing. [channel: side-effect (no expensive op when unchanged)]
2. Cache-update PRECEDES the expensive reconcile, so a reconcile that itself changes the signal (or faults) does not re-trigger forever. [channel: ordering]
3. The throttle interval is advisory for CORRECTNESS but required for PERFORMANCE on slow/network backings (a missed change is caught on the next interval, not lost). [channel: unchecked - timing]
4. The state bitset is the SINGLE SOURCE of menu enable-state - menus are never enabled ad-hoc; they are a pure function of the bitset, so the same selection always yields the same menus. [channel: state-diff (menu bitset == f(state bitset))]

## EVIDENCE
Main.aii CheckPattern (LastPatternTime vs when, redraw desktop on change); CheckWindows (NetLatency=30s throttle, LastNetTime; walkWindow CheckWindow only past the interval); CheckWindow (windDate vs cached -> DatesDiffer -> rebuild); the menu.aii DeskIconState/DeskWindState/LastIconState/LastWindState compare-and-apply; CheckSysParams/CheckScrollBars/CheckLECursor as further probes. Finder.equ icon* and win* STATE bitsets.

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
