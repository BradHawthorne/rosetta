# prim.hi.coupled_settings_panel — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.coupled_settings_panel`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.hi.coupled_settings_panel — CANONICAL SPEC (the persistent-settings CDEV panel template)

**CANONICAL PRIMITIVE:** prim.hi.coupled_settings_panel
**TAGS:** {level: manager, form: spec-only}  DOMAIN: hi/

> Owned-redrawn distillation of the GS/OS 6.0.1 Monitor control panel as a worked instance of a persistent-settings panel (Monitor.aii, DAL 1992). The thin manager SCAFFOLD that composes the distilled primitives into a settings panel; the per-message handler BODIES are ORIGINAL composition (not themselves distilled primitives), per the compose-vs-distill rule.

## ALGORITHM (language-neutral, owned-redrawn)

A persistent-settings control-panel plug-in implements the CDEV message subset {Create, Init, Hit, About} (prim.hi.cdev_client_contract) with this body shape:
  CREATE  : build the panel's controls from the rControlList (NewControl2 from the plug-in's resource); stash the host window pointer in a global (for later menu retargets).
  INIT    : LOAD each control's value from the persistent store (prim.io.indexed_popup_setting_bind, the +1 on read); then ESTABLISH any inter-control constraints (prim.hi.mutual_exclusion_menu_gate's initial-disable).
  HIT     : dispatch on the control ID (a second bounded table); for a plain setting control, persist its value (the -1 on write); for a constrained control, run the coupled-gate (enable-old / write / disable-new); for a packed-bit setting (the checkbox), read-modify-write the shared store byte.
  ABOUT   : build the about/help text control from a statText resource.

The panel is STATELESS across opens (the store is the truth); the host re-syncs system state from the store on close (updateSSfromBRAM).

## DATA MODEL
- the rControlList (MonitorsList): an array of control-template pointers (5 pop-ups + 1 checkbox) + a 0 terminator.
- the about control list (MonitorAbout): the statText template.
- a saved host-window-pointer global (wind) for menu retargets.
- the two-level dispatch: message -> handler (Dispatch table), then control-ID -> handler (HitDispatch table).

## INVARIANTS
1. THE PANEL IS A COMPOSITION, NOT A PRIMITIVE: its handler bodies COMPOSE bram_param_accessor + indexed_popup_setting_bind + mutual_exclusion_menu_gate + popup_embedded_menu_edit + control_template + cdev_client_contract — mark the bodies ORIGINAL.
2. CREATE-THEN-INIT ORDERING: controls must exist (Create) before their values are loaded (Init); a panel that loads in Create would read controls that don't exist.
3. SAVE THE WINDOW POINTER IN CREATE: later handlers (the menu retargets) need the window; capture it once at Create from data1.
4. HIT IS DOUBLE-DISPATCHED: message=Hit then a bounded table on the control ID — each control type has its own persist body; reserved IDs hit a no-op.
5. STATELESS ACROSS OPENS: no in-memory setting state survives close; the store is reloaded every Create/Init.
6. CONSTRAINTS ESTABLISHED AT INIT, MAINTAINED AT HIT: the inter-control invariant is set up once (Init) and preserved on every relevant hit (the gate's enable/write/disable).

## EVIDENCE
- Monitor.aii Dispatch table (Init=4/Create=7/About=8/Hit=10 live, rest ignore) + HitDispatch table (popups 1/2/5 -> StuffBRAM, 3/4 -> CarefulColors, 6 -> hitCheckBox).
- doCreate: NewControl2(window, 3, #MonitorsList) + save wind. doInit: the load loop + DisableSomeColors. doAbout: NewControl2(window,3,#MonitorAbout).
- the rControlList MonitorsList + MonitorAbout in MonitorData.aii.

## PROVENANCE
GS/OS 6.0.1 Monitor control panel — David A. Lyons, 1992; Michael V. Stein (6.0 original). (c) Apple 1990-1992. occ. 1. COMPOSES cdev_client_contract / indexed_popup_setting_bind / mutual_exclusion_menu_gate / popup_embedded_menu_edit / control_template / bram_param_accessor. Owned-redrawn; bodies ORIGINAL, no Apple code copied.

## IMPL (LAYER 2)
spec-only scaffold; a Pascal/C panel skeleton on demand (the 4 handlers as stubs that call the composed primitives).
