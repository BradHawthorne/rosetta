# prim.hi.listmgr_dynamic_member_build — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.listmgr_dynamic_member_build`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Build a List Manager (List2) SCROLLING LIST at RUNTIME by growing a member-record handle in place -- the PRODUCER/builder side of the List Mgr (the library owns sort/compare/type-select/select, but not BUILD).

## ALGORITHM
A member record is a fixed 5-byte struct {dataPtr:long @+0, selByte:byte @+4}; all records live in ONE growable handle (the memberList). To ADD an entry: HUnlock the memberList handle, GetHandleSize, add MemRecSize(5), SetHandleSize (grow), HLock (the unlock-resize-relock dance). Allocate a SEPARATE handle sized (namelen+1) for the pascal-string name, deref it, copy the whole name (incl. length byte) in. Compute the new record's slot = memberListBase + count*5 (count via Times5 -> mul_shiftadd), write the name-handle's deref'd POINTER into dataPtr and ZERO the selByte (not-selected). Bump the count. The list is reached statelessly by GetCtlHandleFromID (control id 1) each message (no saved handle). Later: NextMember2 + SelectMember2 scroll-to/show the selected member; ResetMember2 ($131C) returns the selected index for the commit; SortList2 sorts (-> pluggable_compare_sort). The list control template carries recSize=5 + the single-selection flag.

## DATA MODEL
member record {dataPtr:long@+0, selByte:byte@+4} size 5 (MemRecSize); List1Control template {pCount 14, height 10, recSize 5, single-selection pstring, listcontrol $89000000}; memberList handle (grown by stride); per-member name handle (namelen+1, attrs $C018); List1Count (the live count). _NextMember2 / _SelectMember2 / _ResetMember2 ($131C) / _SortList2 / _GetCtlHandleFromID.

## INVARIANTS
- GROW BY FIXED RECORD STRIDE: the memberList handle grows by exactly MemRecSize(5) per add; a new record's offset = count*stride (no per-byte realloc). [channel: record-layout]
- UNLOCK-RESIZE-RELOCK: the memberList handle is HUnlock'd before SetHandleSize and HLock'd after (the MM resize-while-locked rule); errors at any step abort the add with carry set. [channel: side-effect + errcode-value]
- EACH MEMBER OWNS A SEPARATE NAME HANDLE: the record holds a deref'd POINTER into a per-member name handle (not an inline string); the selByte starts 0 (not selected). [channel: record-layout]
- ID-INDEXED, STATELESS ACROSS MESSAGES: the list is found by GetCtlHandleFromID(1) each time, so build/find/select work without a cached control handle. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
midi.aii BumpMemRec (HUnlock; GetHandleSize; clc adc #MemRecSize; SetHandleSize; HLock; NewHandle (FPath+3 len)+1; deref; Times5 offset into memberList; store dataPtr; sep ldy #4 sta #0 (selByte); @CopyLoop copy name incl length); List1Control (recSize 5, height 10, single-selection); InitCDEV (_NextMember2 from top + _SelectMember2 to show); CloseCDEV FindSelected (_ResetMember2 $131C -> selected index); MemRecSize equ 5; movemidi (PrePickFlag sets selByte $80 on the configured one).

## PROVENANCE
Michael V. Stein 6/20/90. occ. 1. COMPOSES growable_handle_array (occ-bump substrate) + the List-Mgr member-record model; partners pluggable_compare_sort (the sort) and list_selection_model (the select/show).
