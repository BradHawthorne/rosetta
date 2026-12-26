# prim.hi.dialog_item_as_control - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/

OWNED - NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

## ALGORITHM (language-neutral)
A dialog is NOT a bespoke widget container - it is a WINDOW whose CONTENT is an ordinary control list, and EVERY dialog item IS a Control Manager control. The Dialog Manager owns NO drawing, hit-testing, or storage of its own; it is a thin policy layer that (1) maps an item-TYPE to a control DEFPROC, (2) creates the item via the Control Manager, and (3) stores the dialog-specific (itemID, itemType) pair in the control record's otherwise-unused refCon field.

Create-item (NewDItem):
1. Validate itemType in [MinItemType..MaxItemType]; strip the high ItemDisable bit ($8000) for the lookup but PRESERVE it in the stored type.
2. Resolve the DEFPROC: standard controls (Button/Check/Radio/ScrollBar) carry a packed varCode-style long in a parallel table (e.g. $00000000/$02000000/$04000000/$06000000 = the standard CDEF with the variation in the high byte); pseudo-items (StatText/LongStatText/EditLine/Icon/Pic/UserItem) carry an IMPORTed defproc pointer. The item-type, normalized to a 0-based index and scaled *4, selects the table slot - the DATA-twin of call_dispatch over a procptr table.
3. Special-case folds BEFORE the generic path: UserCtlItem (caller supplies the defproc, title:=empty); UserCtlItem2 (defproc/title/param read from a caller param-block); ScrollBarItem (the item defproc is consulted up-front via getinitview/getinittotal/getinitvalue to seed view/total/value, then the defproc ptr is appended to an EXPANDED control record); the default Button gets a BOLD_BUTT outline flag.
4. _NewControl with refCon = (itemType<<16 | itemID). The (id,type) now lives WHERE every later call finds it: ctl->refCon. Disabled items keep the $8000 type bit so the pump can reject them.

Resolve-item: GetControlDItem walks the window control list (or uses _FindControl) and matches refCon.loword==itemID. Every Get/Set/Hide/Show/Enable/Disable call is therefore a control op keyed by the refCon id.

## DATA MODEL
- item record = a standard 62-byte control record (prim.hi.control_record) + optional per-type tail (StatText: font/face; ScrollBar: the item defproc ptr).
- refCon (4 bytes) repurposed: loword=itemID, hiword=itemType(|ItemDisable). iitemid==CtrlRefCon, iitemtype==CtrlRefCon+2.
- DefProcTable: parallel arrays indexed by (itemType-ButtonItem); standard slots = packed varCode longs into the std CDEF, pseudo slots = IMPORTed defproc longs.
- part codes (the test message answers): inStatText=9, inEditLine=11, inUserItem=12, inLongStatText=13, inIconItem=14, inLongStatText2=15 - layered ON TOP of the standard control part codes.

## INVARIANTS
- The Dialog Manager stores nothing the Control Manager could store: id+type live in refCon, geometry in CtrlRect, value in CtrlValue. NO parallel item array.
- ItemDisable ($8000) is carried IN the stored itemType, never in a side table; the modal pump masks it to decide return-vs-swallow.
- A pseudo-item (StatText/Icon/...) is a real control whose defproc answers only draw/test/recSize and is otherwise inert - so the whole item layer is uniform under DrawControls/FindControl/TrackControl.
- recSize MUST be answerable WITHOUT dereferencing/repositioning the control (the 7-Oct-88 SEG fix): a defproc that sets the port on the recSize message corrupts a control that has no port yet. (Look-only-by-construction at the item granularity.)
- The default-button ID and current-edit-item ID are stored in the WINDOW record just past wport (defbutID, edittextID) - the dialog record is a window record extended by DLGSIZE, dlgtype+edittextID+defbutID.

## EVIDENCE
DefProcTable (NewItem.asm) is a literal procptr table indexed by item-type; NewDItem's CallNewControl path passes refCon=(itemType<<16|itemID); GetIText/SetIText/SelIText/ModalDialog all read ctl->refCon for the (id,type) - proving the item==control identity is load-bearing, not incidental. The 7-Oct-88 (StatText/Icon) and 28-Jan-87 (LineEdit) recSize-no-deref fixes are the source-grounded form of the draw/recSize-is-inert invariant.

## PROVENANCE
GS/OS 6.0.1 Dialog Manager v3.3 NewItem.asm/DHeader.asm - Jean-Charles Mourey, Harry Yee, Dan Hitchens, Steven Glass, David A. Lyons; (c) Apple 1986-1993. occ. 1. The 4th source-grounded instance of the defproc_dispatch family (dialog-item specialization). Behavior understanding; no Apple code copied.
