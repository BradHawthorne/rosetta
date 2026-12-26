# prim.io.robust_config_file_access — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.robust_config_file_access`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Read/write a config file with GS/OS-error CLASSIFICATION and RECOVERABLE RETRY -- the hardened file-op wrapper a control panel needs so a missing/locked/write-protected/full disk yields the right message and a Try-Again, never a wedge.

## ALGORITHM
hfo (handle file operation) wraps Open + Read/Write + Close with a full error-classification ladder: (1) OPEN; on success VERIFY the opened file's filetype matches the wanted type (a sanity/identity check) and, for the ATInit file, SetMark to the trailing record before I/O. (2) ON fileNotFound: if the missing file is Printer.Setup AND the op is WRITE, CREATE it (create_pblk, access $C3, the right filetype) and retry the open; if it is a READ, CLEAR the in-memory record to defaults (a missing config reads as empty, not an error). (3) ON volNotFound (disk ejected): show the 'reinsert your startup disk' RECOVERABLE alert (hre) -> Try Again loops back to the open; Quit aborts. (4) ON write-protect ($2B): the 'disk is write protected' recoverable alert (hre) -> Try Again / Quit. (5) ON invalidAccess: DISTINGUISH file-locked vs volume-access-denied by reading the file's access word and testing the write-enable bit -- a clear write-enable => 'the file is locked' (fileLockedMsg), else => 'Access Denied' (a fatal stop alert). (6) ON volumeFull: the 'disk is full' stop alert. (7) ANY fatal error invalidates the control-panel rect (InvalRect) and sets diskerr so the caller knows the data file is unusable. hre is the recoverable-error engine: a screen-centered (320/640) StopAlert template with OK='Try Again' / Cancel='Quit', returning 0 (retry) or $ffff (quit). RECOVERABLE (reinsert/write-protect) errors LOOP; FATAL (access/full/generic-IO) errors show-and-abort.

## DATA MODEL
hfo inputs {w1=class-1 call ($2012 read/$2013 write), w2=wanted filetype, w3=keep-open flag}; open_pblk/rw_pblk/close_pblk/sm_pblk/create_pblk param blocks. diskerr (0=ok, error#, 1=user-quit). The recoverable set = {volNotFound, writeProtect $2B}; the fatal set = {invalidAccess(->locked|denied), volumeFull, generic}. hre template hredlg{centered rect, OK=TryAgain, Cancel=Quit}. The access-word write-enable bit = $0002.

## INVARIANTS
- MISSING CONFIG IS NOT AN ERROR: a fileNotFound on READ clears the in-memory record to defaults; on WRITE it CREATEs the file -- the config simply starts empty, the panel never errors on first run. [channel: output (defaults path) + side-effect (create)]
- FILETYPE VERIFY AFTER OPEN: the opened file's filetype must equal the wanted type before I/O proceeds (don't read a foreign file as the config). [channel: errcode-value]
- RECOVERABLE ERRORS LOOP, FATAL ERRORS ABORT: reinsert-disk + write-protect re-prompt (Try Again loops to the open); access-denied/full/IO show a stop alert and set diskerr. [channel: side-effect (retry vs abort)]
- LOCKED vs DENIED IS DISAMBIGUATED BY THE ACCESS WORD: invalidAccess is split by testing the file's write-enable bit -- clear => 'file locked', set => 'access denied' -- two distinct user messages. [channel: errcode-value (access-word bit $0002)]
- FATAL ERROR INVALIDATES THE PANEL: a fatal data-file error InvalRects the control-panel rectangle and sets diskerr=1 so the caller stops trusting the config. [channel: side-effect]
- TAIL-RECORD I/O VIA SetMark: a file whose record sits at the tail (ATInit) is positioned with SetMark before read/write. [channel: side-effect (mark)]

## IMPROVEMENT
bugfix-encoded

## EVIDENCE
netprinter.aii hfo: _OpenGS; on carry `cmp #fileNotFound` -> printer.setup+write => _CreateGS create_pblk + retry / read => clear prec loop; `cmp #volnotfound` -> hre(emess2) Try-Again loop; filetype verify `lda open_pblk+$e/cmp w2`; SetMark sm_pblk for the AppleTalk file; the class-1 I/O `pushl #rw_pblk/pushw w1/jsl stack_entry($e100b0)`; `cmp #$2b`(write-prot) -> hre(emess5); `cmp #invalidAccess` -> `lda open_pblk+$C/and #$0002` locked-vs-denied (fileLockedMsg vs emess3); `cmp #volumeFull` -> emess6; InvalRect cprect + `sta diskerr`. hre: dwh/InitCursor/center 320|640/`_StopAlert hredlg`(OK=ok/Cancel=quit) -> 0 retry / $ffff quit.

## PROVENANCE
Michael V. Stein (the file-op wrapper + hre), Monte Benaresh (the fileLocked-vs-access split + create_pblk, 2/4/91). occ. 1 (NEW; the recoverable config-file access wrapper).
