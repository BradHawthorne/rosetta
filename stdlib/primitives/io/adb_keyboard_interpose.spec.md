# prim.io.adb_keyboard_interpose — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.adb_keyboard_interpose`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1 Easy Access). No Apple code copied.

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Interpose on the keyboard at the ADB-micro lane (BELOW the toolbox Event
Mgr — contrast `event_stream_filter` which overlays the Event toolset) so every keystroke can be filtered
and re-injected before it reaches the system. Install: (1) DISABLE the key-micro's keyboard autopoll
(`setModes` command, bit-0) so the micro stops auto-posting keys; (2) register an **SRQ completion routine**
for the keyboard device (ADB address 2, register 0) via `SRQPoll` — now the micro raises SRQ when a key is
pressed and the completion runs with a pointer to the key data; (3) the completion reads the key data,
runs the filter pipeline, and RE-INJECTS the (possibly transformed) keys via the micro's `keyCode` command
(`synthetic_key_injection`). Teardown reverses (re-enable autopoll, remove the SRQ entry). On ROM-03+
machines the micro implements StickyKeys/MouseKeys natively, so the interpose is INSTALLED ONLY on ROM-01
(`machine_capability_gate` on the ADB version).

**DATA MODEL.** ADB commands: `setModes` (autopoll enable/disable, bit-0 = keyboard), `keyCode` (inject),
`SRQPoll {completionPtr, addr|reg}` (register the completion for addr 2 reg 0). The completion entry ABI:
stack = {rtlAddr1, rtlAddr2, dataPtr}; `[dataPtr]` = key-data length, `[dataPtr]+1` = the 2 raw key bytes
(2-key rollover). The micro RAM bytes (`mcMicroStatus $12`, `mcStickyBits $11`) are readable via
`ReadKeyMicroMemory` for state on ROM-03.

**INVARIANTS.**
- DISABLING AUTOPOLL IS REQUIRED before SRQ-driven key handling — otherwise the micro both auto-posts AND
  SRQs, double-delivering keys.
- The SRQ completion is entered in 8-bit native mode (M/X clear-of-16); it MUST rep/sep around 16-bit work
  and exit with carry clear + the dataPtr removed from the stack (the documented completion contract).
- THE INTERPOSE IS ROM-VERSION-GATED: on ROM-03 the micro does this natively → do NOT install (occ-bump
  `machine_capability_gate`; the 12/5/90 Mensch fix changed an exact `adbVerROM03` equality test to a
  `bge` LEVEL test so it correctly covers ALL pre-ROM-03 micros, not one). `improvement: bugfix-encoded`.
- Disabling autopoll can be UNDONE by a buggy peer routine (the BRAM-setup `ToSetBRAM` issues an ADB abort
  that re-enables autopoll) → a defensive re-patch is required (see `defensive_repatch_after_callee`).
- The injected keys inherit live modifier state (the micro builds the event) — see `synthetic_key_injection`.

**EVIDENCE.** `PatchKeyboard`: `ldx #1; ldy #setModes; lda #%00000001; jsr SendADBInfo` (autopoll off);
`pea KBCompletion>>16/KBCompletion; pea $02; _SRQPoll` (register completion for addr 2 reg 0); the
BRAMSetupVec patch + `_SetHeartBeat KMSTATUSTask`. `Install` ROM gate (`cmp #adbVerROM03; bge @skip` — the
12/5/90 Mensch level-test fix, comment: "Don had a bug here … level test to insure the key micro is earlier
than rom 03"). `KBCompletion` the documented completion stack frame + `clc; rtl` exit. The Easy Access
equates `setModes` (via E16.ADB), `mcMicroStatus/mcStickyBits/adbVerROM01/03`.

**PROVENANCE.** GS/OS 6.0.1 Easy Access `PatchKeyboard`/`Install`/`KBCompletion` — Don J.
Brady (orig.), JLM/Mensch (12/5/90 ROM-01 level-test fix), Apple 1989-1990. occ. 1.
improvement: `bugfix-encoded` (the level-test ROM gate).  compat_tier: apple2-firmware.

---

## PROVENANCE
Easy Access - Brady/JLM-Mensch/DAL (Apple 1989-91). Owned-redrawn. occ. 1.
