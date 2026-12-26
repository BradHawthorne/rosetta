# prim.hi.icon_label_list_cell — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.icon_label_list_cell`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: The control panel's DEVICE-LIST / ICON-BAR: a scrolling List-Manager view whose every member is an ICON + centered LABEL cell with selection/open dual-state, backed by a SPLIT-HANDLE member-record model so the volatile per-plug-in data stays in relocatable handles rather than being copied into the member array.

## ALGORITHM
TWO halves. (A) MEMBER-RECORD BUILD (BuildTheMemRec): allocate ONE locked+fixed member array sized count*LISTMEMSIZE (via _Multiply), then per plug-in fill a fixed record whose fields are POINTERS into three separate parallel handles: oMemName = (items-handle base + oCDevItemName) i.e. into the harvested items handle; oMemIcon = (icons-handle base + the item's iconOffset); plus oMemCDevNumber (0-based index), oMemState (the Open bit copied from the item's window field), and oMemItemPtr (a back-pointer to the source CDevItem). The heavy data (names/icons/paths) is NOT duplicated -- it lives in the items/icons/paths handles which must stay locked while the list draws. Then NewList2(drawProc=the cell LDEF, members, count), SortList2(case-insensitive), SelectMember2(1). (B) PER-MEMBER CELL DRAW (MainListDraw = the LDEF; List Mgr pushes {listCtlHandle, memberRecPtr, rectPtr} and the proc must strip 12 bytes + RTL): copy the rect to a local, EraseRect it; compute the icon MODE word = (member base mode with the Selected bit cleared) OR (Selected if oMemFlags bit7 set); compute the icon X = center ((right-left)/2 - 28 + left) then +14 in 320 mode then forced EVEN (icon alignment); DrawIcon(icon, mode, x, top+2); then the NAME -- StringWidth it, and if wider than TheListWidth(95) call SetCharExtra(-1) to CONDENSE and re-measure, center it between left/right, MoveTo(left, bottom-2), DrawString; if selected, InvertRect a tight box around the name; CharExtra is saved before and restored after.

## DATA MODEL
member record LISTMEMSIZE=18: oMemName(L@0), oMemFlags(W@4; bit7 selected), oMemIcon(L@6), oMemState(W@10; bit1 open), oMemCDevNumber(W@12), oMemItemPtr(L@14). listControl template (rez ID=1): listMemHeight=$21(33), listMemSize=$12(18), listView=3, draw-proc pointer left $0 in the resource and supplied at runtime by NewList2. Three parallel handles: CDevItemsHandle (fixed CDevItem records), CDevIconsHandle (packed icons addressed by per-item iconOffset), CDevPathsHandle (packed class-1 paths). TheListWidth=95 (the condense threshold).

## INVARIANTS
- SPLIT-HANDLE MODEL: member records hold POINTERS into the items/icons/paths handles (which MUST be locked while drawing); the member array is REBUILT, not patched, when the population changes. [channel: record-layout]
- THE LDEF RUNS IN LIST-MGR CONTEXT AND CALLEE-POPS 12 BYTES: the draw proc strips its 3 long params and RTLs (the List-Mgr member-draw calling convention). [channel: side-effect (stack discipline)]
- SELECTION IS A DRAW STATE, NOT STORED DATA: selected = oMemFlags bit7 (List Mgr sets it); the draw derives the icon Selected mode bit AND the name InvertRect from it; the persistent 'open' marker is a SEPARATE bit (oMemState bit1). [channel: output]
- WIDTH-FIT BY CONDENSE, NOT TRUNCATE: an over-wide label is squeezed via SetCharExtra(-1) and re-measured -- never clipped or ellipsized (contrast menu_path_ellipsize char-truncation). [channel: output]
- RESOLUTION-AWARE ICON X: the centered icon X is +14 in 320 mode and forced even (icon-DMA alignment); the cell width comes from the passed rect. [channel: output]

## IMPROVEMENT
none

## EVIDENCE
CtlPanel.aii FixUpListControl (_Multiply count*LISTMEMSIZE; NewHandle $C000 locked+fixed; BuildTheMemRec; NewList2 #MainListDraw; SortList2 case-insensitive; SelectMember2 1). BuildTheMemRec (oMemName from items base+oCDevItemName; oMemIcon from icons base+iconOffset; oMemCDevNumber; oMemState open-bit from oCDevItemWindow; oMemItemPtr back-ref). MainListDraw (EraseRect; @ComputeIconModeWord = state&$FFFE | selected(oMemFlags bit7); @ComputeIconXCoord = ((right-left)/2-28)+left, GetMasterSCB bit7 320->+14 force-even; DrawIcon; StringWidth + SetCharExtra(-1) condense if >= TheListWidth; centered DrawString at bottom-2; InvertRect on oMemFlags bit7; restore CharExtra; strip 12 + rtl). rez listControl ID=1 listMemSize=$12 listMemHeight=$21.

## PROVENANCE
David A. Lyons (20-Feb-91 'displays the scrolling list of icons'; 2-Mar-91 strip leading blanks; 23-Jul-91 CharExtra restore; 6-Feb-92 split-handle item back-pointers). occ. 1 (NEW composite; CONSUMES list_member_draw + scrolling_list_viewport).
