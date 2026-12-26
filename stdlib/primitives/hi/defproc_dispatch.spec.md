# prim.hi.defproc_dispatch — CANONICAL SPEC (Mac HI behavior, spec-primary)

**CANONICAL PRIMITIVE:** `prim.hi.defproc_dispatch`
**TAGS:** `{level: hi-behavior, form: spec-only}`
**DOMAIN:** `hi/` (Mac HI behavior)

> **Mac HI behavior spec-only demonstrator.** This entry is the LAYER-1 CANONICAL SPEC of a Mac HI **behavior**
> primitive whose value is the *understanding* (logic/behavior), not portable 68k code. It lands
> **SPEC-ONLY FIRST**; the LAYER-2 best-fit impl (**C** defproc by default — manager/HI level maps
> to `c` via the pascal ABI — or **Pascal** for the IM-shaped record, or an asm kernel for a hot
> inner path) is **filled ON DEMAND** when it needs to be callable. It exists to prove the two-layer
> shape holds for 68k-source behavior primitives **without needing any 68k code**.
>
> **OWNED — NO APPLE CODE COPIED.** This is an owned behavior SPEC: it *describes the technique* (the
> message-coded definition-procedure dispatch idiom common to windows/controls/menus). No Apple source,
> resource, or byte sequence is reproduced; the technique is re-stated in our own words, the way one would
> describe a published interface contract.

---

## ALGORITHM (language-neutral)

A **definition procedure** ("defproc": a window `WDEF`, control `CDEF`, or menu `MDEF`) is a single entry
point that a toolbox manager calls to realize the *behavior* of one class of HI object, dispatched by a
**message code**. The object's data record stores a *variation code* and a *handle to its defproc*; the
manager never hard-codes per-class behavior — it sends the defproc a message and lets it answer.

The dispatch contract:

1. The manager loads the object's defproc handle from the object record.
2. It calls the defproc with `(varCode, objectHandle, message, param)` where:
   - **varCode** — the variation within the class (e.g. a control's button-vs-checkbox style).
   - **message** — one of a fixed small set: `init`, `draw` (often with a sub-part selector), `calcRegions`
     (compute the structure/content regions), `test` (hit-test a point → a part code), `dispose`, and a
     few class-specific extras (e.g. `drag`, `grow`, `autoTrack`).
   - **param** — message-dependent payload (a point for `test`/`draw`, a region accumulator for
     `calcRegions`, etc.).
3. The defproc switches on **message**, performs that one behavior using the object record + varCode, and
   returns its answer (a part code, a region, or void) through the result/param slot.
4. The manager interprets the answer generically (highlight the returned part, clip to the returned
   region, …) — it stays class-agnostic.

This is the **extensibility seam** of the HI: new HI object classes are added by writing a new defproc,
not by editing the manager. It is also exactly the **Appearance/theming interception point** —
re-skinning intercepts the `draw`/`calcRegions` messages and redraws per the active
scheme, while leaving every other message (and thus all semantics: hit-testing, sizing, state) untouched.

## DATA MODEL

- **objectRecord** — the window/control/menu record; carries `varCode`, the `defprocHandle`, the object
  rectangle/region, and class state (value, min/max, hilite, flags).
- **message** — small enumerated code (init / draw[+part] / calcRegions / test / dispose / class-extras).
- **param** — union by message: a `Point` (test/draw), a region handle (calcRegions), nil (init/dispose).
- **result** — a part code (test), a region (calcRegions), or void.

## INVARIANTS

- The manager is **class-agnostic**: it only knows the message protocol, never per-class drawing/sizing.
- A defproc answers **only** the message it is sent; it must not mutate semantic state on a pure `draw`
  (draw is presentation-only — the basis of the "skin is look-only" compat guarantee).
- `test` returns a part code consistent with what the most recent `calcRegions`/`draw` laid out.
- `dispose` releases exactly what `init` allocated (no leak, no double-free).
- The call uses the **pascal ABI** (callee-pops, left-to-right args) — the authentic toolbox idiom; a C
  impl bridges via the `pascal` keyword + `__saveds` (defproc prologue) capability already in the C toolchain.

## EVIDENCE

Recognized as the message-coded definition-procedure dispatch idiom that the classic Mac Toolbox uses
uniformly for windows, controls, and menus (and that the Appearance Manager later parameterized by theme).
The understanding is the deliverable: it is the recognition vocabulary for the next recovery AND the design
corpus that tells an implementer exactly where to intercept for a look-only re-skin. Correctness of any future
impl is argued against the INVARIANTS above (manager-agnostic, draw-is-inert, region/part consistency).

## GS/OS-CONCRETE INSTANCES

The SPEC above is the language-neutral idiom; the GS/OS realizations supply its first **source-grounded**
instances (Mac HI behavior realized over GS/OS guts). Three GS/OS entries were distilled and CONVERGE here
(they keep their own GS/OS-specific entries for the guts factor; this SPEC is unified + the
provenance/occurrence folded in):

- **WDEF** — `prim.hi.cdef_dispatch`'s window sibling: WDefProc.asm `docDefProc` + `taskTable` (ops 0..10:
  wDraw/wHit/wCalcRgns/wNew/wDispose/wGetDrag/wGrowFrame/wRecSize/wPosition/wBehind/wCallDefProc); wHit part
  codes (wInDesk/wInDrag/wInGrow/wInGoAway/wInZoom/wInInfo/winContent/wInFrame/wInControl). The 21-Sep-90
  too-narrow-title fix PROVES `draw` that ignores the structure-region clip is a defect — source evidence
  for the look-only invariant. The manager-side handoff is the distinct `prim.hi.defproc_handoff`; the
  escape-message extensibility is `prim.hi.defproc_subrequest`. (Dan Oliver; Steven Glass; Harry Yee; DAL.)
- **CDEF** — `prim.hi.cdef_dispatch` (ControlMgr defprocs.asm): message set draw(0)..winStateChange(19), the
  `cmp #max / bcs null / asl / tax / lda task_list,x / pha / rts` trampoline, the additive 13->20 message
  growth (the additive-message invariant). Operates on `prim.hi.control_record` (the frozen 62-byte layout).
  (Steven Glass; David A. Lyons; Harry Yee; Eric Soldan.)
- **MDEF** — `prim.hi.mdef_dispatch` (MenuMgr menumgr.asm `dispatch`): the standard/custom fork on the
  MenuProc field, the draw-title cooperative fallback. Operates on `prim.hi.menu_record`. The popup
  control<->menu bridge is `prim.hi.popup_cdef_bridge`. (Dan Oliver; Harry Yee.)

All three confirm the message-coded class-agnostic dispatch + the draw-is-inert invariant on real source.
The `prim.io.typed_converter_registry` (ResourceMgr) is a fourth, off-HI sibling of the SAME
"dispatch a registered typed proc by a small message" technique (SPEC unified, both impl facets kept).

## PROVENANCE

Mac sources — System 7.1 / Copland HI (def-proc dispatch idiom) — occ. 1; **+ GS/OS 6.0.1 concrete instances
(WindMgr WDEF, ControlMgr CDEF, MenuMgr MDEF) — Dan Oliver, Steven Glass, Harry Yee, David A. Lyons, Eric
Soldan; (c) Apple 1986-1993.** occ. **4** (Mac idiom + 3 GS/OS realizations). Behavior understanding;
no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

- **Default `c`:** a `pascal`-ABI defproc entry that switches on `message`; `__saveds` prologue.
  Chosen because the C-defproc capability already lives in the toolchain and the manager/HI level
  maps to `c`.
- **`pascal`:** preferred only if the object record/interface is cleaner kept as an
  Inside-Macintosh-shaped Pascal record.
- **`asm`:** only for a hot inner path (e.g. a tight region-fill) called from the C defproc.

When this needs to be callable, fill the chosen artifact under `hi/`, flip this entry's `form` from
`spec-only` to the impl form(s), thread any asm into `primitives.macros.asm`, add a test, and (if a GS/OS
impl of the same behavior already exists) perform the **spec↔impl merge**: unify the SPEC, keep the best
impl (Mac HI behavior realized over GS/OS guts).
