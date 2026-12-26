# prim.system.fake_handle_struct - CANONICAL SPEC (structural)

TAGS: {level: structural, form: spec-only}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
The 'synthetic handle' idiom: fabricate a Memory-Manager-handle-SHAPED struct in static or stack memory whose first long is a pointer to fixed (ROM/static) data, then pass &struct where an API expects a real handle - so static data can be fed to handle-taking calls WITHOUT allocating a real, movable, MM-tracked handle.

In the alert path two layers stack:
1. IconHandleStruct: a 20-byte fake handle record (mm_handle_model shape) reserved in the tool's static globals; AddIcon stores the chosen (320/640-mode, mode-selected) static icon-bitmap POINTER into the struct's addr long, yielding a 'handle' the Icon item defproc can dereference.
2. The icon ITEM template is then built ON THE STACK (sbc the template size off SP, fill itemID/itemRect/itemType/itemDescr=the-fake-handle/value/flag/color in place) and passed by address to GetNewDItem - a transient template that never needs heap allocation. Odd-X dialog positions compensate the icon X by 1 so the 4-bit color phase stays aligned.

## DATA MODEL
- fake handle = {addr:LONG := &staticData, then attr/owner/size... usually unused/zero} (the 20B mm_handle_model layout, only the addr long live).
- the bitmap pointer set into it is mode-selected from a 3-entry table (Stop/Note/Caution) x {320,640}.
- the stack-built item template = the dialog item template record (id/rect/type/descr/value/flag/color) materialized transiently below SP.

## INVARIANTS
- The fake handle is NEVER given to the Memory Manager (no Dispose/Lock/move) - it is read-only static; the MM must never see it as one of its own blocks.
- Only the addr long need be valid; the consumer (an inert draw/recSize defproc) dereferences addr and reads the pointed-to static bitmap, nothing else.
- The stack-built template lives only for the duration of the GetNewDItem call; SP is restored by the exact template size afterward (sbc N ... clc adc N).
- Mode + odd-X are presentation-only adjustments (320 vs 640 art, +1 X for color phase) - no semantic effect.

## EVIDENCE
IconHandleStruct (Alert.asm) DS.B 20 (the handle-record size); AddIcon stores Icon640Table[x]/Icon320Table[x] into [IconHandleStruct]; CreateIcon does tsc/sbc#24 to carve the template, fills iconitemID/Rect/Type/Descr/Value/Flag/Color, GetNewDItem, then adc#24 to restore. The 26-Aug-91 odd-X + 13-Oct-91 X=20 DAL fixes are the color-phase invariants.

## PROVENANCE
GS/OS 6.0.1 Dialog Manager v3.3 Alert.asm - Jean-Charles Mourey, David A. Lyons; (c) Apple 1986-1993. occ. 1 (the icon-as-handle path; the stack-built-template idiom recurs wherever a transient toolbox record is needed). Behavior understanding; no Apple code copied.
