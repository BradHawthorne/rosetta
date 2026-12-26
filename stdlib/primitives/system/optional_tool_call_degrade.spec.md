# prim.system.optional_tool_call_degrade — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.optional_tool_call_degrade`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 QuickDraw II Auxiliary + LineEdit). No Apple code copied.
> ROLE: The optional-dependency toolcall guard — invoke a tool-set entry that may NOT be present (its tool set was never loaded, or the specific function does not exist on an older ROM) and degrade gracefully instead of dying. On carry-set, discriminate the error CLASS: a low-range "dispatcher" error means the Tool Locator returned WITHOUT ever entering the tool, so the pushed argument frame is still on the stack and the tool never ran — reclaim exactly that frame and continue in a degraded state (either SKIP the missing feature or SUBSTITUTE an always-present-primitive emulation). Any higher error is a genuine in-tool error where the normal toolbox stack convention already held, so proceed untouched. A caller-side membrane that lets a manager reach for a non-guaranteed toolcall without adding it to its hard dependency list.

## ALGORITHM
A caller that leans on an OPTIONAL tool pushes the call's result-space + input parameters and invokes the tool macro. On return the carry flag classifies the outcome and the accumulator carries the error code:

- **Carry clear** — the tool ran; take the normal path.
- **Carry set** — failure; branch on the error CLASS in A.

The robust form (QDAux `SetThisShitUp`, called by `iDrawPicture`) discriminates: `cmp #$0003 / bcs FMInstalled`. Error `>= $0003` is a genuine in-tool error — the tool WAS dispatched and already popped its inputs per the standard toolbox return, so join the normal path WITHOUT touching the stack. Error `< $0003` is a DISPATCHER error — the tool set (here the Font Manager, which QDAux does not depend on) or, on a pre-3.2 ROM, the specific function is absent, so the Tool Locator bounced back without entering the tool and left every pushed word on the stack. Reclaim exactly that frame (`pla / pla / pla` = the 6-byte `_InstallFont` argument frame) and continue in the degraded state: the font is simply never installed and `DrawPicture` keeps going with the port's current font.

The LineEdit variant (`Do_Draw`) is the same shape with the class check ELIDED — it ASSUMES any `_SpecialRect` failure is "function not found" on a pre-3.2 ROM — and it chooses the SUBSTITUTE branch of the degrade rather than the skip branch. It repairs the stack by adjusting SP directly (`tsc / clc / adc #8 / tcs` = the 8-byte `_SpecialRect` argument frame) and then reproduces the tool's visual effect from primitives that are always present: `_EraseRect` the enclosing rect in the background color, `_PenNormal`, `_SetPenSize` keyed on `_GetMasterSCB` (2 px wide in 640 mode, 1 px in 320), a solid-black pen, then `_FrameRect` — the framed edit-line box that `_SpecialRect` would have drawn. Either way the call site never aborts.

## DATA MODEL
- **Optional tool entry:** a toolbox macro whose tool set / function is not guaranteed present (`_InstallFont`, `_SpecialRect`).
- **Result contract:** carry = success(clear)/failure(set); A on failure = the error code.
- **Error taxonomy:** dispatcher class = the low reserved range ($0001–$0002) meaning "tool set not loaded" or "function not present on this ROM"; `>= $0003` = a real in-tool error. The discriminant constant is $0003.
- **Orphaned stack frame:** on a dispatcher error the N pushed words (result-space + input args) survive and must be reclaimed. N is call-specific: 3 words / 6 bytes for `_InstallFont`; 4 words / 8 bytes for `_SpecialRect`. Two reclaim idioms are used — an explicit pull sequence (`pla` × N) or a direct SP adjust (`tsc / adc #frame / tcs`).
- **Degrade action:** either NOTHING (skip; the feature is quietly absent) or a fixed sequence of primitive calls that reproduce the tool's effect (substitute).

## INVARIANTS
- DISPATCHER FAILURE LEAVES THE ARGUMENT FRAME ON THE STACK: when the Tool Locator cannot route the call, it returns carry-set WITHOUT the tool running, so none of the pushed input/result words were consumed; the guard must remove exactly `sizeof(pushed args)` — 3 words via `pla` × 3 for `_InstallFont`, 4 words via `tsc / adc #8 / tcs` for `_SpecialRect`. Under- or over-repairing corrupts the caller's frame. [channel: side-effect (stack discipline)]
- ERROR CLASS IS DISCRIMINATED BY A MAGNITUDE THRESHOLD, NOT A SPECIFIC CODE: dispatcher-class errors occupy the low range ($0001–$0002); the robust guard tests `cmp #$0003 / bcs`, treating only `< $0003` as "tool absent → degrade" and `>= $0003` as a real in-tool error whose stack is already balanced. The simple variant skips the check and assumes any failure is a dispatcher error. [channel: internal (error taxonomy)]
- DEGRADE IS SKIP-OR-SUBSTITUTE, NEVER ABORT: with the optional tool gone the caller either proceeds without the feature (QDAux: the font is not installed, `DrawPicture` continues) or emulates it from guaranteed-present primitives (LineEdit: `_EraseRect` + mode-keyed `_SetPenSize` + `_FrameRect` stand in for `_SpecialRect`). The optional dependency is never declared as required, so this guard is the only thing that makes the call safe. [channel: output (rendered result)]

## IMPROVEMENT
none

## EVIDENCE
- **Primary (QDAux `pics.asm`, discriminating / skip form):** `SetThisShitUp` (label ~L751), reached from `iDrawPicture` (`jsl SetThisShitUp / bcs Error`, ~L646). The guard block (~L903–L916): `PushLong #0 / PushWord #0 / _InstallFont / bcc FMInstalled / cmp #$0003 / bcs FMInstalled / pla / pla / pla` then `FMInstalled`. The revision history above the routine (~L602–L613) states the rationale verbatim: `_InstallFont` is called although "the Font Manager is not one of the tools that QDAux is dependent on," it breaks "from the Finder when someone trys to 'Show Clipboard'" with the Font Manager unloaded, so a carry check cleans the stack and continues; a later note (17 May 88, Steven Glass) "Added check to above to make sure that the error was a dispatcher error" — the `cmp #$0003` threshold. The `pla` × 3 exactly matches the `_InstallFont` fontID-long + scaleWord = 6-byte frame.
- **Folded variant (LineEdit `lineeditproc.asm`, assume-dispatcher / substitute form):** `Do_Draw` (`CmdTable` slot 0, label ~L301). Draw block (~L376–L414): `pushzptr <Rect / PushWord #0 / PushWord #$FFFF / _SpecialRect / bcc SpecialRectOK` else `tsc / clc / adc #8 / tcs` (repairs the 8-byte frame) then `_EraseRect`, `_PenNormal`, `_GetMasterSCB` → `pea 2` (640) / `pea 1` (320) `_SetPenSize`, `_SetSolidPenPat`, `_FrameRect`, join at `SpecialRectOK`. Header note (06 Feb 89, Harry Yee, ~L21–L24): "we now check if SpecialRect returns an error… I assume that the error is a dispatcher error, i.e. function not found… in the case of pre-3.2 system disks, I then clean up the stack and call EraseRect and FrameRect instead." (Both routines source-line-verified against the original GS/OS 6.0.1 source; the worklist's parenthetical "error class ≥ 3 is a dispatcher error" is inverted — the source treats `< $0003` as the dispatcher class.)

## PROVENANCE
GS/OS 6.0.1 QuickDraw II Auxiliary (QDAux / `pics.asm`, `SetThisShitUp`) + LineEdit (`lineeditproc.asm`, `Do_Draw`). Apple 1988-92 (pics.asm revisions 5 May 88 / 17 May 88 / 4 Jan 91; lineeditproc.asm 6 Feb 89). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Absorbs the folded leaf `prim.system.toolcall_fallback_on_dispatch_error` (the LineEdit substitute form). Cross-refs: `prim.system.pointer_highbit_flags` / dispatcher-error conventions of the Tool Locator; the "clean up still-pushed args" pattern shares the caller-side stack-repair discipline seen across manager glue.
