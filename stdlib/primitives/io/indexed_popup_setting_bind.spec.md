# prim.io.indexed_popup_setting_bind — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.indexed_popup_setting_bind`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.indexed_popup_setting_bind — CANONICAL SPEC (bidirectional pop-up-value <-> persisted-index binding with the 1-based/0-based offset)

**CANONICAL PRIMITIVE:** prim.io.indexed_popup_setting_bind
**TAGS:** {level: structural, form: asm}  DOMAIN: io/

> MODE-S source-input distillation of the GS/OS 6.0.1 Monitor control panel's pop-up<->BRAM round-trip (Monitor.aii, DAL 1992). Owned-redrawn. Binds a pop-up control's value to a persisted enumerated setting with two systematic conventions: (1) the control value is 1-based (MenuMgr item numbers start at 1) while the stored value is 0-based (the enum index) -> a +1 on load, -1 on store; (2) the control ID and the store index are an AFFINE pair (store_index = ctlID + base) so one counted loop drives all controls.

## ALGORITHM (language-neutral, owned-redrawn)

LOAD (store -> control), per control id in 1..N:
  store_index := id + BASE         (Monitor: BASE=$17, so ids 1..5 map to BRAM $18..$1C)
  raw := ReadBParam(store_index)    (0-based)
  SetCtlValueByID(window, id, raw + 1)   (+1: 0-based enum -> 1-based menu item)
STORE (control -> store), on a hit to control id:
  raw := GetCtlValue(ctlHandle) - 1       (-1: 1-based menu item -> 0-based enum)
  WriteBParam(raw, id + BASE)

The loop is a single down-counter (Monitor: `lda #5/sta counter; @next ... dec counter; bne @next`), and SetCtlValueByID is invoked by the raw dispatcher `ldx #$3c10 / jsl $E10000` (tool 16 / call $3C, SetCtlValueByID) — see prim.system.raw_tool_dispatch.

## DATA MODEL
- N pop-up controls, ids 1..N; an affine map id -> store_index (= id + BASE).
- the control value domain is 1..M (menu items); the stored domain is 0..M-1 (the enum). The bijection is value = stored+1.
- the persisted store = prim.io.bram_param_accessor bytes (here BRAM $18..$1C).

## INVARIANTS
1. THE +1/-1 OFFSET IS SYSTEMATIC AND PAIRED: load adds 1, store subtracts 1; they MUST be exact inverses or the setting drifts by one each round-trip. (The single most common bug class this primitive prevents.)
2. AFFINE ID<->INDEX MAP: store_index = ctlID + BASE is a fixed convention; it lets ONE counted loop populate all controls and lets the hit handler derive the store index from the control ID alone (StuffBRAM: `lda data2 / adc #$17 / tax`).
3. LOAD AT BUILD, STORE ON HIT: the round-trip is event-driven — populate every control once at panel build (doInit), persist exactly the one control that was hit (StuffBRAM), never a blanket write-back.
4. VALUE-BY-ID, NOT BY-HANDLE, ON LOAD: load uses SetCtlValueByID (the control may not be in a convenient handle yet); store uses GetCtlValue on the hit handle (already in hand). Both are valid; the asymmetry is deliberate.
5. THE STORE IS THE TRUTH: controls are stateless across opens; their value is always (re)derived from the persisted index (-> the panel can be closed/reopened with no in-memory state).

## EVIDENCE
- Monitor.aii doInit @next: `lda counter / adc #$17 / tax / jsr ReadBatteryParam / inc a (the +1) / pha / ...window... / pei counter (id) / ldx #$3c10 / jsl $e10000 (SetCtlValueByID) / dec counter / bne @next`.
- StuffBRAM: `_GetCtlValue / pla / dec a (the -1) / pha / lda data2 / adc #$17 / tax / ...WriteBatteryParam`.
- the same five `SetCtlValue(ReadBParam($18..$1C)+1, GetCtlHandleFromID(...))` round-trip in Monitor.pii confirms the +1 convention independently.

## PROVENANCE
GS/OS 6.0.1 Monitor control panel — David A. Lyons, 1992; Michael V. Stein (6.0 Pascal twin). (c) Apple 1990-1992. occ. 1. CONSUMES prim.io.bram_param_accessor + prim.system.raw_tool_dispatch. MODE-S; no Apple code copied.

## IMPL (LAYER 2)
asm `_LoadPopupFromStore &wind,&id,&base` / `_StorePopupToStore &ctlHdl,&id,&base` macro pair; the +1/-1 + affine map baked in. INPUT: window/handle, id, base. CLOBBERS: A,X + stack for the calls.
