# prim.io.view_state_sidecar - CANONICAL SPEC (io, per-container versioned UI-state persistence)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/
OWNED - NO APPLE CODE COPIED. Format + behavior re-stated in our own words.

## ROLE
Persist a container's UI presentation state - which view, the window's geometry, and EACH item's user-chosen position + color - in a small sidecar file per container, so reopening the container restores exactly the layout the user arranged; versioned so the format can evolve with forward/backward compatibility.

## DATA MODEL (the Finder.Data file, filetype $C9, language-neutral)
  HEADER (versioned): { version word; the window content rect; y-origin; x-origin; view-mode; the zoomed-to rect; info-bar-present flag; 2 reserved longs; item-count; total record bytes; record-start offset }.
  ITEM ARRAY: per item a { record-length; color (high byte); y; x; pascal name } record - the name is the join key back to the live directory entry.
  (An OLDER format version - FDid/FDsize/FDyOrg/FDxOrg/FDview/FDiconPos w/ IPOS* records - is read for backward compat; new files are written in the current version.)

## ALGORITHM
  SAVE (on close / on quit / FinderSaveAll): for each container window, write the header from the window's live state + one item record per icon from its live position/color, keyed by name.
  LOAD (on open): read the header (dispatch by version), set the window geometry/view, then for each live directory entry, look up its saved position by NAME and place the icon there; new (unsaved) items get an auto-placed default slot.
  The file is SPARSE-padding-aware (zero-padded so it stores efficiently on ProDOS - the equ's 'PADDING' note).

## INVARIANTS
1. The name is the JOIN KEY: a saved position applies to a live item iff the names match; a renamed/deleted item's saved record is harmlessly orphaned (cleaned on next save). [channel: output]
2. VERSION-dispatched read: an old-version file is read via the old layout, never misparsed; a new field is additive (old readers ignore it / new readers default it). [channel: output (backward/forward compat)]
3. Save is IDEMPOTENT and total (re-saving an unchanged window yields the same file modulo padding). [channel: record-layout]
4. A missing/corrupt sidecar is non-fatal: the container opens with default auto-layout. [channel: unchecked - graceful-degrade]
5. Position is in the container's own coordinate space (origin-relative), so it survives window moves. [channel: output]

## EVIDENCE
Finder.equ: the new FDataVersion/FDataRect/FDataYOrigin/FDataXOrigin/FDataView/FDataZoomRect/FDataInfoBar/FDataReserved1,2/FDataItems/FDataRecSize/FDataStartAt header; the IconPOSLength/IconPOScolor/IconPOSy/IconPOSx/IconPOSname item record; the OLD FDid/FDsize/FDyOrg/FDxOrg/FDview/FDiconPos + IPOS* layout (backward-read); DATAFTYPE $C9; FinderVer/OldRootVer/RootVer; the 'PADDING ... sparses the best on a ProDOS disk' note; FDataBufSize=5000. util.aii setInfo/FinderSaveAll write path.

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
