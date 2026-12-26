# prim.io.polymorphic_output_sink_commit — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.polymorphic_output_sink_commit`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 TextEdit). No Apple code copied.
> ROLE: A polymorphic output-sink resolver + committer. TextEdit's GetText / GetTextAsBlock / GetStyleInfo output verbs let the caller name WHERE a result should land as a tagged union of FOUR destination kinds — a raw pointer the caller already owns, an existing handle to be resized, a "give me a fresh handle" request, or a resource to be loaded-or-created. A verb-mask sub-field discriminates the union. The ACQUIRE phase collapses any of the four to ONE uniform, size-fitted, locked write-pointer (DestPtr); the body then produces bytes obliviously through DestPtr; the COMMIT phase mirror-releases each kind on the same tag (nothing / unlock / write-the-handle-back / AddResource-or-MarkResourceChange). A one-word `MustAddResFlag`, latched during acquire from the resource load result, carries the absent-vs-present verdict forward to the commit's add-vs-change decision. The pattern occurs twice inside TextEdit — the text-buffer copy (findBufferPtr / releaseBuffer) and the style-record copy (ExtractStyles head / cleanup).

## ALGORITHM
Two mirrored phases wrapped around a sink-agnostic body.

ACQUIRE (`findBufferPtr`; `ExtractStyles` head): mask the verb (`BufferVerb & textIsMask`, or `OutputStyleVerb & refIsMask`) to a 2-bit tag {pointer=0, handle, resource, newHandle} and branch:
- **pointer** — the caller's ref IS the buffer; copy ref → DestPtr and return. No allocation, no lock.
- **handle** — `SetHandleSize(ref, computedLen)`; on failure abort; `LockHandle`; deref → DestPtr.
- **newHandle** — `GetLargeHandle(computedLen)` → NewBufferHandle; `LockHandle`; deref → DestPtr.
- **resource** — `stz MustAddResFlag`; `_LoadResource(type = VerbToResourceType(verb), id = ref)`. If it loads: `SetHandleSize` + `LockHandle`. If it fails with **$1E06 (resource-not-found)**: `dec MustAddResFlag` (→ $FFFF = "must add later") and fall through into the newHandle allocate path. Any OTHER error → memoryError.

All resolved paths converge at `@lockIt`/`@setPtr` (`LockHandle` then `stax DestPtr`), so everything downstream sees one locked pointer. On an unrecoverable alloc failure `@memoryError` does `pla / rts` — it pulls one return address off the stack so control returns to the primitive's grandparent (aborting the whole call), see cross-ref `caller_frame_skip_return`. `ExtractStyles` additionally guards the verb up front (`and #¬refIsMask / bnel verbError`) rejecting a verb that sets any bit outside the 2-bit tag field → `teInvalidVerb`.

BODY (between the phases): writes the result through DestPtr, blind to which sink kind produced it — the text fill loop in `text.aii`, the style-record copy in `ExtractStyles` (`copyItems`).

COMMIT (`releaseBuffer`; `ExtractStyles` `cleanup`): re-mask the SAME verb → the SAME 4-way branch:
- **pointer** — nothing to release.
- **handle** — `UnlockHandle(ref)`.
- **newHandle** — write NewBufferHandle back into the caller's slot `[ref]` (delivering the allocated handle as an out-param), then `UnlockHandle`.
- **resource** — `UnlockHandle(NewBufferHandle)`; then consult `MustAddResFlag`: minus ⇒ `_AddResource(handle, attrs $0300, type, id)` (it was absent — register it); else `_MarkResourceChange($FFFF, type, id)` (it existed — flag dirty).

The commit returns the deferred `BufferErrorFlag` (buffer-overflow) if it was latched by the body.

## DATA MODEL
- verb word: a low sub-field = destination tag {pointer, handle, resource, newHandle} PLUS a data-kind sub-field (which resource type). `findBufferPtr` reads the tag at `textIsMask` (%00011000, bits 3-4); `ExtractStyles` reads it at `refIsMask` (%00000011, bits 0-1). Same four semantic values, different bit position.
- ref (long): overloaded by tag — a raw pointer (pointer kind), an existing handle (handle kind), the caller's handle-output slot (newHandle kind), or a resource ID (resource kind).
- NewBufferHandle (long): the manager-allocated handle used by the newHandle and resource kinds.
- MustAddResFlag (word): 0 ⇒ the resource already existed (commit will CHANGE it); $FFFF ⇒ it was absent (commit will ADD it). Latched in acquire, consumed in commit.
- computed length: `BufferLength` (text) or `TempLong = GetStyleRecordSize` (styles) — the size every handle-backed sink is fitted to.
- DestPtr (long): the single uniform, locked write-pointer the body draws through.

## INVARIANTS
- FOUR SINK KINDS COLLAPSE TO ONE WRITE-POINTER: one verb tag selects pointer / existing-handle / new-handle / resource, but every path resolves to a single size-fitted locked DestPtr so the body is sink-agnostic. [channel: input (verb tag) -> internal (DestPtr)]
- ACQUIRE AND COMMIT ARE MIRRORED ON THE SAME TAG: each kind's acquire step has an exact commit twin (pointer↔nothing, handle↔unlock, newHandle↔writeback+unlock, resource↔unlock+add/change); the body between them touches no sink state. [channel: internal]
- MustAddResFlag CARRIES THE ABSENT/PRESENT VERDICT ACROSS THE PHASES: decided in acquire by the `$1E06` load result, consumed in commit by the `bmi @addTheRes` add-vs-change branch — the only bit of resource state that survives the body. [channel: internal]
- HANDLE STAYS LOCKED FOR THE BODY'S DURATION: every handle-backed kind `LockHandle`s in acquire and `UnlockHandle`s in commit, keeping DestPtr valid across the write against Memory Manager compaction. [channel: side-effect (Memory Manager lock state)]
- ONLY NEW-HANDLE IS WRITTEN BACK TO THE CALLER: exclusively the newHandle commit stores NewBufferHandle into `[ref]`, delivering the fresh handle as an out-param; the resource kind does NOT (its ref is a resource ID, not a handle slot). [channel: output (caller's handle slot)]
- RESOURCE TYPE IS DERIVED FROM THE SAME VERB: `VerbToResourceType` maps the verb's data-kind sub-field to the concrete resource type (rPString / rCString / rC1Input / rC1Output / rTextBox2 / rTextBlock; rStyleBlock for the style mirror). [channel: input -> side-effect (Resource Manager)]

## IMPROVEMENT
none

## EVIDENCE
`text.aii` (TextEdit), labels source-verified:
- `findBufferPtr` (acquire): `and #textIsMask` tag decode, `@doPointer` (ref→DestPtr), `@doHandle` (SetHandleSize+LockHandle), `@doNewHandle` (GetLargeHandle), `@doResource` (`_LoadResource` → `@makeNewRes cpx #$1E06` absent-detect → `dec MustAddResFlag` → fall into `@doNewHandle`); convergence at `@lockIt` (LockHandle) / `@setPtr` (stax DestPtr); `@memoryError` `pla / rts` grandparent-abort.
- `releaseBuffer` (commit twin): `and #textIsMask` re-decode, `@doHandle` UnlockHandle, `@doNewHandle` write NewBufferHandle → `[BufferRef]` + UnlockHandle, `@doResource` UnlockHandle(NewBufferHandle) + `lda MustAddResFlag / bmi @addTheRes` → `_AddResource` (attrs `#$0300`) vs `@changeTheRes` `_MarkResourceChange` (`#$FFFF`); `allDone` returns `BufferErrorFlag`.
- `VerbToResourceType`: maps the verb data sub-field → rPString / rCString / rC1InputString / rC1OutputString / rTextBox2 / rTextBlock.
- `ExtractStyles` (the mirror for style records): `extractIt` acquire (`and #¬refIsMask / bnel verbError` guard, `GetStyleRecordSize` → TempLong sizing, the same four `@doPointer/@doHandle/@doNewHandle/@doResource` branches, the same `$1E06`/`MustAddResFlag` handling), `copyItems` body, `cleanup` commit twin (same 4-way release, `rStyleBlock` resource type, `_AddResource`/`_MarkResourceChange`), errors via `verbError` (teInvalidVerb) / `memoryError`.
- Equates (`GlobalEquates`): `textIsMask equ %00011000` with `textIsPointer=%00000000`, `textIsHandle=%00001000`, `textIsResource=%00010000`, `textIsNewHandle=%00011000`; `refIsMask equ %00000011` with `refIsPointer=0`, `refIsHandle=1`, `refIsResource=2`, `refIsNewHandle=3`.
- Vars (`GlobalVars`): `BufferRef` long, `BufferVerb` word, `NewBufferHandle` long, `MustAddResFlag` word.
(Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against `text.aii` by label.)

## PROVENANCE
GS/OS 6.0.1 TextEdit (GSToolbox/TextEdit/text.aii — `findBufferPtr` / `releaseBuffer` / `ExtractStyles`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07) — the polymorphic output-sink acquire/commit convention behind TextEdit's GetText-family and GetStyleInfo output verbs; the sparse first pass captured the individual handle/resource calls but not the unifying 4-kind sink dispatch. Occurs twice within TextEdit (text-buffer + style-record mirror). Cross-refs: `caller_frame_skip_return` (the `@memoryError` grandparent-return abort), `transient_resource_borrow` (the load/dispatch/release resource idiom).
