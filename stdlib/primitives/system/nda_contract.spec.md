# prim.system.nda_contract — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.nda_contract`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.system.nda_contract`  {level: structural, form: spec-only}  DOMAIN: system/

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** The GS/OS New-Desk-Accessory module contract: a loadable HI module the Desk
Manager opens/closes/runs through a fixed 4-entry vector header + metadata. The header is a fixed layout: four
code longs (Open, Close, Action, Init) + a period word (how often the Desk Mgr calls the action/run for the
NDA) + an event-mask word (which event classes the NDA wants) + a menu-line pascal string (with the `\H`
disable marker + a `**` menu-ID placeholder the Desk Mgr fills). The four entry points have a fixed register/
stack ABI: Open returns a GrafPortPtr on the stack; Action takes a code in A + an event pointer in X/Y and
returns a handled flag; Init takes 0=shutdown / nonzero=startup in A. The NDA bootstraps via MMStartUp (its
owner ID) + the Desk-Mgr menu ID, and (when it needs deferred work) schedules itself on the Desk-Mgr run queue.

**DATA MODEL.** The header longs {Open,Close,Action,Init} + period word + eventMask word + menuStr (pascal,
`\H`) + menuID (`**`). The 4 ABIs (Open→port on stack; Action: A=code, X/Y=eventPtr, →handled; Init: A=0/≠0).
Owner ID from `_MMStartUp`; menu ID from the header. `runAction` = the Action code that means "run".

**INVARIANTS.**
- Fixed 4-vector header order {Open, Close, Action, Init} + period + eventMask + menu string — the Desk Mgr
  reads this layout by offset.
- Open returns the GrafPortPtr on the stack; Init's A selects startup(≠0)/shutdown(0); Action's A is the code.
- The NDA tracks its own opened/already-shutdown state (idempotent open/close) and reconciles to system changes
  (close itself if the screen mode changes out from under it — see the masterSCB watchdog).
- Deferred/periodic work goes through the Desk-Mgr run queue ($A55A-signatured task), not a busy loop.

**EVIDENCE.** `Main.a` `NDAHeader` (`dc.L NDAOpen/NDAClose/NDAAction/NDAInit; dc.W 60*4; dc.W updateMask+activeMask;
menuStr '--Video Keyboard\H'; menuID '**'`). `NDAOpen` (returns port on stack, `sta 4,s/6,s`), `NDAAction`
(`cmp #runAction`, busy guard), `NDAInit` (`tax;beq shutdown`, MMStartUp owner ID). occ-bump siblings:
`fst_module`/`driver_module`/`cdev_host_contract` (the other GS/OS module contracts).

**PROVENANCE.** GS/OS 6.0.1 Video Keyboard `Main.a` `NDAHeader`/`NDAOpen`/`NDAClose`/`NDAAction`/`NDAInit` — Don
J. Brady, Apple 1989-92. occ. 1.

## PROVENANCE
GS/OS 6.0.1 aug.videokeyboard (owned-redrawn, no Apple code copied). occ. 1.
