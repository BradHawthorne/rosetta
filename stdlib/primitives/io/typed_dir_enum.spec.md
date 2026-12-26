# prim.io.typed_dir_enum - CANONICAL SPEC (structural)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Build an in-memory INVENTORY of the typed members of a directory by walking it once, classifying each entry by file-type (and a sub-type), and appending it to the matching one of several growable, handle-backed lists -- the lists being directly consumable by a list/picker UI. It is the 'scan a folder of plug-ins and bucket them by kind' primitive.

1. Pre-allocate each target list as a Memory-Manager handle sized for a small initial count of fixed-size entries; reset the running byte-size of each list to 0.
2. Open the directory; iterate entries (GetDirEntry by incrementing displacement) until exhausted.
3. Per entry: skip empties; reject by file-type (only the plug-in type); then CLASSIFY by the auxiliary type into bucket A / bucket B / a special singleton (here: printer / port / the one AppleTalk driver). Bump that bucket's count.
4. APPEND to the bucket: ensure room -- if the current byte-size + one entry exceeds the handle size, grow the handle by a couple of entries' worth and re-dereference; then write the entry (a leading mem-flag byte for the list manager, then the name pstring) at the running offset and advance the byte-size.
5. On any allocation/open error, dispose every partially-built list and return the error (all-or-nothing inventory).

## DATA MODEL
- per bucket: a handle, a running byte-size (the append cursor), a count.
- a list entry: [memFlag:byte][name:pstring] of a fixed stride (the List-Mgr member layout), so the lists drop straight into a list control.
- the directory param block: type/auxtype/name fields filled by each GetDirEntry; the type/auxtype constants are the classifier.
- grow policy: grow by 2 entries when full (amortized), re-deref after every SetHandleSize (handles move).

## INVARIANTS
- CLASSIFY BY (TYPE, AUXTYPE), NOT BY NAME: membership is metadata-driven, so adding a new plug-in is a file-drop, not a code change (the additive-extensibility property).
- GROW-ON-DEMAND, RE-DEREF AFTER GROW: the handle may move on SetHandleSize, so every append re-reads the pointer; the size check is (size+entry > handleSize), grow else proceed.
- ALL-OR-NOTHING: any failure disposes ALL partial lists (no half-built inventory leaks); the empty-list case is explicit downstream (an empty bucket has count 0 and is never indexed -- the 23-Jun-88 'empty list trashes memory' fix lives in the CONSUMER's default-pick, reinforcing that count 0 must be checked).
- LIST-MGR-READY: entries carry the leading mem-flag byte the list manager expects, so the inventory IS the picker's data with no re-marshalling.
- SINGLETON SPECIAL CASE: a uniquely-handled member (the AppleTalk driver) is split out by auxtype into its own slot rather than a bucket, because it drives a different UI path.

## EVIDENCE
SetupDriverLists (printmgr.asm) GetMem(ListEntrySize*10) x2, _Open '*/system/drivers', loops _Get_Dir_Entry, filters EntryType==$BB then EntryAuxType 1->InsertPrinterList / 2->InsertPortList / 3->NoAppleTalk+CopyString. InsertInList GetHandleSize, grows by 2*ListEntrySize when (size==listSize or below), re-derefs, writes [0:memflag][len][name] at size+5. Error disposes both lists. The Jun-1988 fixes (empty-list random-length-byte trash, the corresponding-port check) are the source-grounded count-0 invariants.

## PROVENANCE
GS/OS 6.0.1 Print Manager v3.2 printmgr.asm (SetupDriverLists/InsertPrinterList/InsertPortList) - Steven Glass (List-Mgr inventory 1987), Harry Yee (the empty-list hardening 1988), Suki Lee; (c) Apple 1986-1993. occ. 1. Behavior understanding; no Apple code copied.
