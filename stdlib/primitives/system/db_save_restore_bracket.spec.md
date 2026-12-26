# prim.system.db_save_restore_bracket — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.db_save_restore_bracket`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
When the toolbox calls back into application code (a StdFile dialogHook, a filterProc, a member-draw proc), the Data Bank register holds the TOOLBOX's bank, not the app's — so the app's SHORT-addressed globals (and any library that assumes a particular DB) resolve to the wrong bank. This bracket fixes it: (1) SaveDB pushes the current DB (phb), loads the bank-byte of a known app-globals symbol (^ThisError -> the ~globals segment), sets DB to it (pha/plb), and returns the SAVED old DB (as a word with the bank in the high byte) so the caller can restore it. (2) The callback body runs with the correct DB and freely touches globals. (3) RestoreDB(savedDB) sets DB back to the saved value (lda savedDB; pha; plb) and unwinds. The pair brackets the callback's global access exactly. The header comment in uWindow.inc.p is explicit: 'Do not make any calls that use the libraries or use short addressing without setting the dbr to ~globals.'

## DATA MODEL
savedDB: integer (the old DB value in the high byte of a word). ^appGlobalSym: the bank byte of a symbol guaranteed to live in the app's globals segment (here ^ThisError in ~globals). No heap, no DP — pure register bracket on the stack.

## INVARIANTS
- SaveDB returns the OLD DB and RestoreDB must be given exactly that value — a mismatched restore leaves the toolbox running with the app's DB (faults on the toolbox's own short-addressed state).
- The bank loaded is the bank of an app-GLOBALS symbol (^ThisError) — using a code-segment symbol's bank sets DB to the wrong segment; the globals segment is the one short-addressing must resolve into.
- The bracket MUST wrap the WHOLE callback body that touches globals/libraries — touching a global before SaveDB or after RestoreDB reads the toolbox's bank.
- SaveDB/RestoreDB are themselves DB-agnostic on entry (they establish/restore explicitly) so they are safe to call from the toolbox's DB.
- This is the NARROW fix (DB only) — it does NOT save DP or the pascal frame; if the callback needs a full app environment, the broader tool_callframe applies instead.

## EVIDENCE
MacRez.asm SaveDB PROC (phb; lda #^ThisError; pha; plb; pla; sta 4,s; rtl) + RestoreDB PROC (lda 4,s; pha; plb; plb; ... rtl). Used in uWindow.inc.p MyDialogHook (savedDB := saveDB; ... RestoreDB(savedDB)) and uImport.inc.p MyDialogHook. The uWindow DrawThisWindow header WARNING documents the hazard. Recognized as a UNIQUE narrow kernel (DB-only re-establish for toolbox callbacks) distinct from the full tool_callframe.

## PROVENANCE
GS/OS 6.0.1 Teach MacRez.asm (SaveDB/RestoreDB) — Apple, Jim Mensch. occ. 1.

## SIGNATURE
SaveDB: phb; lda #^appGlobalSym; pha; plb; pla (return the old DB in the high byte). RestoreDB(theDB): lda theDB,s; pha; plb; plb (set DB to the passed value, then unwind). Used to wrap any callback the toolbox calls (StdFile dialog hooks, filter procs) where the app must touch short-addressed globals.
