# prim.io.live_rescan_diff_rebuild — CANONICAL SPEC (poll a changing set, rebuild the displayed list ONLY when the count changes)

**CANONICAL PRIMITIVE:** prim.io.live_rescan_diff_rebuild
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> Source-input distillation of the GS/OS 6.0.1 Namer CDEV's live printer/zone rescan (namer.aii rtc/cnd/anl, MVS 1990 + Monte Benaresh 1991). Owned-redrawn. A discovery UI whose source set changes over time (printers appearing/leaving on the network) is kept current by a continuous background re-scan that rebuilds the displayed list ONLY when the result COUNT changes — avoiding flicker and wasted work on an unchanged set.

## ALGORITHM (language-neutral, owned-redrawn)

1. GATE ON FRONTMOST + ENABLED: the rescan runs only while the picker's window is the frontmost window AND lookups are enabled — when the window is backgrounded or teardown raised the disable flag, the loop is a no-op. [rtc: FrontWindow == wptr check; lookupF gate.]
2. POLL ON COMPLETION: each idle tick, if the in-flight lookup has not completed, exit; when it completes, proceed (see async_poll_completion_retry). [cnd: callcompF gate.]
3. DIFF THE COUNT: compare the new response count (responses received) against the count currently displayed; if EQUAL, the set is unchanged — do NOT touch the list (no rebuild, no flicker). [anl: `lda rgotten / cmp plistsize / beq anl3 (same size, return)`.]
4. REBUILD ON CHANGE: if the count changed, copy the new response set into the working buffer, rebuild the List-Manager list from it (NewList2 with the new size), re-sort, re-select the previously-highlighted member, and update the dependent button states. [anl1..anl7.]
5. SELF-RESCHEDULE: after the diff/rebuild, start ANOTHER lookup (continuous tracking). [cndE -> snl.]
6. RE-DISCOVER A MISSING PREREQUISITE: if a prerequisite set was empty at open (e.g. zero zones because the bridge was not up yet) and now appears, fetch it and build its list at run time — the UI heals when the network comes up after the panel opened. [rtc: the numberzones==0 -> gzl + NewList2 path, adapted from the AppleShare CDEV by Mark Day.]

## DATA MODEL
- the source-set call (the async lookup) + its response count.
- the displayed count (the current list size) — the diff key.
- the working buffer (copied from the response buffer only on change) + the List-Manager list it backs.
- the remembered selection (re-applied after rebuild) + a one-shot 'retry-on-empty' counter (don't rebuild-to-empty on a transient zero).
- the frontmost + lookup-enabled gates.

## INVARIANTS
1. REBUILD ONLY ON COUNT CHANGE: an unchanged count means an untouched list — the list is NOT recreated every poll (that would flicker the selection and waste work). The count is the cheap change-detector. [the cmp/beq same-size short-circuit.]
2. FRONTMOST-GATED: the rescan is suppressed unless the picker window is frontmost — a backgrounded panel does not poll the network. [the FrontWindow compare.]
3. PRESERVE SELECTION ACROSS REBUILD: the previously-highlighted member is re-selected (and the list scrolled to show it) after a rebuild, so a live update does not lose the user's selection. [ghp/SelectMember2 after NewList2.]
4. ONE-SHOT EMPTY GUARD: a transient empty result is retried once before the list is rebuilt to empty — the network warming up does not blank the list. [the cnda one-shot from async_poll_completion_retry.]
5. SELF-RESCHEDULING: the loop re-arms a fresh lookup after each pass, so the displayed set tracks the live set continuously (not a one-shot scan).
6. HEAL A LATE PREREQUISITE: a prerequisite that was empty at open is re-fetched and its list built when it appears at run time (the no-zones-then-zones case).

## EVIDENCE
- rtc: NBPBusyF alert; `lda zonelist_pblk.numberzones/and #$ff/bne @have_zones` else gzl + NewList2 + sul + fsz + dzl (the late-zones heal); then `lda lookupF/bne rtc1`; FrontWindow == wptr; `brl cnd`.
- cnd: callcompF gate; retry escalate; `jsr anl`; cndE -> snl (re-arm).
- anl: `lda gmyp_pblk.rgotten/and #$ff/cmp plistsize/beq anl3` (same size, no rebuild); else copy openblock2->openblock, rebuild via ane loop, anl4 sets plistsize, anl6 NewList2 + sul + SelectMember2 + cbs.

## PROVENANCE
GS/OS 6.0.1 AppleTalk Namer CDEV — Michael V. Stein (the rescan), Monte Benaresh (the NBPbusy + late-zones heal, 1991), Mark Day (the late-zones logic, from the AppleShare CDEV v2.0). (c) Apple 1990-1992. CROSS-REF prim.io.nbp_client_session, prim.io.notification_queue_client. No Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only. A C helper `LiveRescan{ poll(newCount) -> if(newCount!=shownCount) rebuild(); reSelect(); reArm(); }` on demand. Live discovery pickers consume this.
