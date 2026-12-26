# prim.hi.privilege_popup_bitfield_codec — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.privilege_popup_bitfield_codec`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Bidirectionally encode a permission-LADDER popup index against a three-bit-across-user-classes access bitfield -- the popup shows 'who has this right' (Nobody/Owner/Group/Owner&Group/Everyone) and edits one access bit across world/group/owner.

## ALGORITHM
For each of the three rights (See Folders = bit0, See Files = bit1, Make Changes = bit2): DECODE (setup_controls, store->control) packs the right's bit out of the three user-class bytes into a 3-bit ladder index: index = (world_bit<<2) | (group_bit<<1) | owner_bit; then NORMALIZE -- if index > 3 it is forced to 7 ('Everyone') and the group+owner bits are set, so only the legal ladder values {0,1,2,3,7} survive (4,5,6 collapse to Everyone). The control value = popupBase + 1 + index, where the rMenu item IDs are {+1,+2,+3,+4,+8} = {Nobody, Owner, Group, Owner&Group, Everyone} (note the +8 for index 7). ENCODE (the Hit arm, control->store) is the inverse: take the hit popup value, decrement to the 0-based index, CLEAR that right's bit in all three user-class bytes, then redistribute the index bits back: for See Folders world |= (idx>>2)&1, group |= (idx>>1)&1, owner |= idx&1 (the other two rights use shifted masks $02/$04). The codec is symmetric: decode(encode(x)) round-trips, and the clamp guarantees the popup can only ever show a legal ladder position.

## DATA MODEL
three popup controls (foldersPopup/filesPopup/changesPopup), each a rMenu of 5 items with IDs base+{1,2,3,4,8}; the 'store' = the AccessRec {world,group,owner} bytes (NOT a BRAM cell -- this is the family difference from indexed_popup_setting_bind). per right a fixed (bit-mask, shift-triple) selecting which bit and how the ladder index maps onto world/group/owner. The item-ID gap (+8 not +5) encodes that ladder value 7 = all three classes.

## INVARIANTS
- LEGAL-LADDER CLAMP: any decoded index > 3 is normalized to 7 (Everyone) AND the group+owner bits are forced set, so the control never displays an illegal {4,5,6} position and the stored bits stay self-consistent. [channel: output (clamped index) + side-effect (forced bits)]
- ENCODE/DECODE ARE EXACT INVERSES per right: the Hit clear-then-redistribute must mirror the setup_controls pack, or the right drifts on each round-trip (the bug class this codec prevents). [channel: record-layout (the bit<->index map)]
- PER-RIGHT BIT ISOLATION: editing one right (e.g. See Files = bit1) clears and re-sets ONLY that bit in each user-class byte, preserving the other two rights. [channel: side-effect (only the target bit changes)]
- ITEM-ID ENCODES THE VALUE: the menu item IDs are base+{1,2,3,4,8} so the control value minus base minus 1 IS the 3-bit ladder index (the +8 carries value 7). [channel: record-layout (item-ID scheme)]

## IMPROVEMENT
none

## EVIDENCE
FolderPriv.c setup_controls: `seeFolders = ((world&1)<<2)|((group&1)<<1)|(owner&1); if(seeFolders>3){seeFolders=7; group|=1; owner|=1;}` (and the analogous seeFiles/makeChanges with $02/$04 masks and shifts); `SetCtlValue(foldersItem1+seeFolders, GetCtlHandleFromID(window,foldersPopup))`. Hit arms: foldersPopup `world&=0xfe; group&=0xfe; owner&=0xfe; world|=(--ctlValue>>2)&1; group|=(ctlValue>>1)&1; owner|=ctlValue&1`; filesPopup uses `&=0xfd` + `(--ctlValue>>1)&2`; changesPopup uses `&=0xfb` + `(--ctlValue)&4`. rDefs.h foldersItem5=foldersPopup+8 (the value-7 gap).

## PROVENANCE
Greg Branche (GAB). occ. 1. MERGE-candidate with indexed_popup_setting_bind + checkbox_bram_bind -> the setting_control_bind family (the access-bitfield-ladder variant).
