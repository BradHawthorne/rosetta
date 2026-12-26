## CANDIDATE 7 — `prim.system.broadcast_request_hook`  (NEW · level: structural · form: spec-only)
### decision: **UNIQUE**  (the SendRequest publish-to-all extensible-content hook)

**Why new**: ShowClipboard makes its window content **app-extensible** via `_SendRequest` — a broadcast
(publish-to-all-or-stop-after-one) request/response with a structured dataIn/dataOut block. This is the
GS/OS extensibility primitive (apps register to draw their own scrap types). It is the cross-leg sibling
of `prim.hi.defproc_dispatch` / `prim.io.typed_converter_registry` (proc-by-message) but at the
SYSTEM-broadcast layer, not a per-class proc table. No existing entry owns the SendRequest model.

### LAYER-1 CANONICAL SPEC
- **ALGORITHM**: a producer publishes a **request code** + a `how` mask (`$8000` = to-all-stop-after-one)
  + a `target` (nil = broadcast) + a `dataIn` block + a `dataOut` block via `_SendRequest`. Registered
  consumers (request procs) are offered the request; one may handle it (carry clear) and fill `dataOut`,
  else the request is **rejected** (carry set) and the producer takes its built-in fallback. The Scrap
  viewer publishes `systemSaysDoClipboard` ($000C) with an `actionCode` (0=draw, 1=control-hit,
  2=kill-controls) so an app can custom-draw its own clipboard type; on rejection it falls back to its
  internal `displayTable` (text/pict/sound/teStyle handlers).
- **DATA MODEL**: dataIn = {actionCode, windowPtr, vert/horOffset, reasonableMaxWidth, controlID};
  dataOut (draw only) = {recvCount, dataHeight, dataWidth, kindPtr}. The request code + block layouts are
  the published contract between system and app.
- **INVARIANTS**: rejection (carry set, recvCount=0) ⇒ producer's built-in path runs (graceful fallback,
  never a hard failure); `$8000` stops after the first handler; the dataIn/dataOut block layout is the
  frozen extension ABI; the producer must define dataOut only for the action that returns data.
- **EVIDENCE**: scrap.asm ShowClipboard `UpdateGuts` (`_SendRequest` of `srqDataIn`/`drawDataOut`,
  `bcs @rejected` → `displayTable` fallback), `HandleClicks` (request $000C actionCode 1), `SendKillControls`
  (actionCode 2), `handleSoundClick` (`srqPlayrSoundSample` $0006). The header's "content of the Clipboard
  window is customizable through SendRequest" block.
- **PROVENANCE**: GS/OS 6.0.1 Scrap Mgr ShowClipboard (Dave Lyons, 17-Aug-92). occ. 1 (SendRequest is a
  system-wide extensibility mechanism).

### LAYER-2 impl: `form: spec-only`
