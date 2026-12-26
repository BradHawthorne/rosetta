# prim.hi.icon_object_model - CANONICAL SPEC (HI-leg, the desktop direct-manipulation object)

TAGS: {level: structural, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED. Record model + behavior re-stated in our own words.

## ROLE
The core data object of a desktop shell: a relocatable heap record (ICONOBJ) that is the on-screen, directly-manipulable PROXY for a file, folder, volume, or device - 'the icon IS the thing'. It carries (a) its place in the containment TREE, (b) the backing object's metadata cache, (c) its visual/interaction STATE, and (d) its resolved appearance (matched icon bundle).

## DATA MODEL (the ICONOBJ record - field GROUPS, language-neutral)
  TREE LINKS:  next, last (a doubly-linked sibling list within a container), mom (the container window's object), wind (the window this icon OPENS into, if any), disk (the owning disk icon).
  IDENTITY/METADATA CACHE:  fileType, auxType/fileInfo, kind-string ptr, fork-flag, block-size, byte-size, create-date, mod-date, device-number + DInfo (for device icons), the FST id, the GetDirEntry option-list.
  GEOMETRY:  y (bottom), x (middle), text-y (list-view), title-half-length, name (pascal string).
  STATE BITFIELD (icFlag):  selected, opened, offline, extended, dup-replaced, copied, deleted, locked; a 4-bit FOREGROUND color nibble + a 4-bit BACKGROUND color nibble; a 4-bit NETWORK-ACCESS nibble (see-files/see-folders/make-changes/owner); network/readable/visited high bits.
  APPEARANCE:  the matched rBundle handle + the OneDoc offset within it + the large/small icon offsets into the shared icon image lists; an optional Info-window back-pointer.
  EXTENDED form:  for an icon that is an alias/visited copy, the original's window position + owner pathname.

## BEHAVIOR
- Containers hold their icons as a doubly-linked list spliced/walked by the list primitives (-> prim.system.list_iterator / pluggable_compare_sort).
- SELECTION is a flag bit toggled by click/shift-click/band-select; the AGGREGATE selection is summarized into the desktop STATE BITSET that drives menu enable (-> deferred_poll_reconcile).
- COLOR is per-icon (a label), stored in the flag nibbles, persisted in the view-state sidecar.
- The object's metadata is a CACHE of the file system; it is reconciled lazily (-> deferred_poll_reconcile) against the real directory.

## INVARIANTS
1. next/last form a consistent doubly-linked list; a splice updates BOTH directions + the container head (else a walk corrupts). [channel: record-layout (link consistency)]
2. The metadata fields are a CACHE - the file system is authoritative; a stale cache is a correctness bug the reconcile fixes, not a data loss. [channel: unchecked - cache coherence]
3. The flag bitfield's color/access NIBBLES are packed into reserved bits of the same word as the boolean state bits; masks (_ICFORECLR etc.) must be used to update one group without clobbering another. [channel: record-layout (masked-field update)]
4. mom/wind/disk parentage is invariant under move WITHIN a container, updated on move ACROSS containers. [channel: side-effect]
5. The extended record is a SUPERSET prefix-compatible with the base record (the base offsets hold; extended fields append) - so code reads base fields uniformly. [channel: record-layout]

## EVIDENCE
IconObj.equ (icNext..icNetworkAccess, ICSIZE; the extended icOldPosY..icOwner, EXTSIZE; ICSELECTED/ICOPENED/../ICLOCKED + ICFORECLR=$0F00/ICBACKCLR=$F000 + ICNETACCESS + the _ICxxx update masks). Finder.equ icon* STATE bitset, view enums (viewByIcon..viewByKind), device-icon types (TypeTrash..TypeServer), the FINDER.DATA per-icon position record (IconPOS*).

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
