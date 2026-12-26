# prim.io.doc_translator_pipeline — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.doc_translator_pipeline`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A pluggable import engine that normalizes several foreign word-processor formats into GS/OS TextEdit's native (text + TEFormat) representation. (1) DISPATCH by file identity: a (fileType,auxType) test (and for type-0 files, an optionList typeCreator probe) selects the reader (AppleWorks classic / AppleWorks GS / MacWrite 5.0). (2) Each reader STREAMS its format and produces TWO outputs: a flat TEXT handle (grown incrementally) and a STYLE-RUN ACCUMULATOR — a resizable array of {textOffset, FontID} entries, one appended (AddStyle) whenever the running font/size/style changes. The readers share the AddStyle accumulator and the same growth discipline (SetHandleSize in chunks, error-unwind on each step disposing every handle allocated so far). (3) NORMALIZE: ConvertStyleHndl collapses the run array into TextEdit's TEFormat shape — a de-duplicated style TABLE (unique TEStyle records) + a style-ITEM list (per-run {dataLength, dataOffset-into-table}) — by linear-searching the table for each run's FontID and appending only new ones; it splices these into a ruler obtained from the live TE record. (4) APPLY: TESetText with the text handle and TEStyleRef(format), then mark the record dirty.

## DATA MODEL
Style-run accumulator: MWriteStyleRecord {margins/justify/tabs header; StyleArraySize:word; StyleArray[]:{theOffset:long, theFontID:FontID}}. TEFormat (target): {version; rulerListLength; theRulerList; then numberOfStyles + TEStyle[] table + numberOfStyleItems + StyleItem[] {dataLength, dataOffset}}. The translation is run-array -> (table + item-list) with table de-dup. FontID: {famNum:word, fontStyle:byte, fontSize:byte} (a long, comparable as fidLong).

## INVARIANTS
- Every style CHANGE appends exactly one run entry at the CURRENT text offset — a missed AddStyle merges two visually-distinct runs; a spurious one fragments and bloats.
- The TEFormat style TABLE is de-duplicated (each unique FontID once) and the item-list references it by offset — emitting a TEStyle per run instead of per-unique-style breaks TextEdit's format and wastes memory.
- Each reader's error path disposes EVERY handle it has allocated up to the failure point (text, block-list, info-array, per-block handles) — a mid-import failure must not leak; the cascade of nested if-_toolErr-then-dispose-all-prior is the load-bearing unwind.
- The last style run's dataLength is open-ended ($7FFFFFFF - lastOffset) so it covers to end-of-text regardless of length.
- The ruler is taken from the LIVE TE record (TEGetText with a ruler request) so the imported text inherits a valid ruler; fabricating one risks a malformed TEFormat.
- MacWrite type-0 files are disambiguated by an optionList typeCreator probe ('WORDMACA'), not by type alone (type 0 is ambiguous) — the filterProc enforces this in the open dialog.

## EVIDENCE
uImport.inc.p: DoImportFile dispatches on (FileType,AuxType) to ReadAppleWorks/ReadAWorksGS/ReadResource+ReadMACAWORD; ReadAWorksGS (block-list + info-array walk + ScanParagraph style codes 1/2/3 -> AddStyle); ReadAppleWorks (GetNextLine record walk + ScanTheLine style bytes -> AddStyle); AddStyle (grow + append {offset,fontID}); ConvertStyleHndl (run array -> de-dup TEStyle table + StyleItem list spliced into the TE ruler) -> TESetText(...,TEStyleRef(StyleHandle),...). Recognized as a UNIQUE manager-level pipeline (format-plugin + style-run accumulator + TEFormat marshal).

## PROVENANCE
GS/OS 6.0.1 Teach uImport.inc.p (ReadAWorksGS/ReadAppleWorks/AddStyle/ConvertStyleHndl) + MacRez.asm (ReadMACAWORD) — Apple, Jim Mensch (MacWrite reader). occ. 1.

## SIGNATURE
import: choose reader by (fileType,auxType) [AppleWorks $1A / AWGS $50/$8010 / MacWrite type-0+optionList]; reader streams the foreign file -> accumulates a TEXT handle + a parallel STYLE-RUN array (AddStyle(fontID,offset) on each style change); ConvertStyleHndl folds the run array + a de-duplicated style table into a TEFormat record; TESetText(textHandle, TEStyleRef(format)).
