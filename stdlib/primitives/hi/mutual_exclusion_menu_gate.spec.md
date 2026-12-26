# prim.hi.mutual_exclusion_menu_gate — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.mutual_exclusion_menu_gate`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.hi.mutual_exclusion_menu_gate — CANONICAL SPEC (live cross-menu dimming that keeps two coupled enumerated settings legal)

**CANONICAL PRIMITIVE:** prim.hi.mutual_exclusion_menu_gate
**TAGS:** {level: hi-behavior, form: spec-only}  DOMAIN: hi/

> MODE-S source-input distillation of the GS/OS 6.0.1 Monitor control panel's text-vs-background color exclusion (Monitor.aii, David A. Lyons 1992). Owned-redrawn, no Apple bytes copied. The reusable technique: two enumerated settings (each a pop-up of the SAME value domain) that may never hold the SAME value are kept legal NOT by validating-and-rejecting after a click, but by LIVE-DIMMING in each menu the item currently chosen by its partner — so the illegal choice is unselectable by construction.

## ALGORITHM (language-neutral, owned-redrawn)

Two controls A and B (here Text-color and Background-color pop-ups) draw from the same N-value menu and are coupled by the rule value(A) != value(B). Maintenance is a pure UI invariant:

1. INITIAL CONDITION (on panel build): read both stored values; in A's menu DISABLE the item equal to value(B); in B's menu DISABLE the item equal to value(A). (Monitor: DisableSomeColors dims, in the back-color menu, the text-color's item; and in the text-color menu, the back-color's item.)
2. ON A HIT to A: (a) first RE-ENABLE in B's menu the item that A previously forced-disabled (B's currently-stored partner item becomes legal again); (b) commit A's new value to the store; (c) re-DISABLE in B's menu the item now equal to A's NEW value. (Monitor: CarefulColors = EnableSomeColors then StuffBRAM; the enable-before-write/disable-after-write ordering is load-bearing.)
3. Symmetric for a hit to B.
4. The disabled item is REMEMBERED per menu (dimmedTextItem / dimmedBackItem globals) so the re-enable step targets the right item even after the partner changed.

The item disable/enable is performed by temporarily retargeting the menu bar to the pop-up control's EMBEDDED menu (see prim.hi.popup_embedded_menu_edit), calling Disable/EnableMItem, then restoring the real menu bar.

## DATA MODEL
- two coupled controls, each a pop-up over the SAME 1..N enumerated value domain.
- per-partner REMEMBERED-DISABLED-ITEM cells (dimmedAItem, dimmedBItem): the menu-item number currently dimmed in each menu on the other's behalf.
- the coupling rule: value(A) != value(B) (a forbidden-equality; generalizes to any binary predicate over the two values).

## INVARIANTS
1. KEEP-LEGAL-BY-CONSTRUCTION: the forbidden value is made UNSELECTABLE (dimmed) rather than selectable-then-rejected — the UI never enters an illegal state, so there is no error path to handle. (This is the load-bearing design choice; an Apple-HI convention — prevent, don't scold.)
2. ENABLE-BEFORE-WRITE, DISABLE-AFTER-WRITE: on a hit, re-enable the partner's old forced-disable BEFORE committing the new value, and re-disable AFTER — else the menus drift (a stale dim on the wrong item, or two dimmed items). [DAL CarefulColors ordering.]
3. REMEMBER WHAT YOU DIMMED: the re-enable must target the EXACT item previously dimmed (cached per menu), not recompute it from the (now-changed) partner value.
4. INITIAL STATE IS GATED TOO: the constraint is established at build time (DisableSomeColors at the tail of doInit), not only on the first hit — the panel opens already legal.
5. SYMMETRIC + IDEMPOTENT: A-hit and B-hit are mirror images; re-running the gate with unchanged values is a no-op (the same item stays dimmed).

## EVIDENCE
- Monitor.aii DisableSomeColors: GetMenuBar; SetMenuToPopUp(back-popup#4); ReadBatteryParam($17+3=text); inc; sta dimmedBackItem; DisableItemA; SetMenuToPopUp(text-popup#3); ReadBatteryParam($17+4=back); inc; sta dimmedTextItem; DisableItemA; restoreMenuBar.
- EnableSomeColors: GetMenuBar; SetMenuToPopUp(text#3); EnableMItem(dimmedTextItem); SetMenuToPopUp(back#4); EnableMItem(dimmedBackItem); SetMenuBar.
- CarefulColors (the hit handler for popups 3 and 4): `jsr EnableSomeColors / jsr StuffBRAM` — enable-then-write; doInit ends `brl DisableSomeColors` (disable-after the initial load). The Pascal twin (Monitor.pii) shows the same 3-step enable/write/disable per case.

## PROVENANCE
GS/OS 6.0.1 Monitor control panel — David A. Lyons (DAL), Sep 1992 (the color-exclusion gating). (c) Apple 1990-1992. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only. A Pascal / C helper `CoupledMenuGate(ctlA, ctlB, ruleFn)` on demand; the asm form is the SetMenuToPopUp + Disable/EnableMItem bracket.
