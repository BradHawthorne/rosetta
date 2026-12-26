# prim.io.postscript_device_query — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.postscript_device_query`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Ask a PostScript printer a CAPABILITY question over PAP and parse its answer -- write a small PostScript query PROGRAM, the device executes it and replies with a single '=='-flushed token, which the caller reads back as a yes/no decision.

## ALGORITHM
Over an open PAP print session (-> pap_print_session): (1) BUILD the query as a PostScript program wrapped in the Adobe document-query convention: '%!PS-Adobe-2.0 Query' / '%%?BeginProcSetQuery <name> <maj> <min>' ... a body that computes a boolean and prints it with '== flush' ... '%%?EndProcSetQuery' / '%%EOF'. (2) OPTIONALLY EMBED A VERSION: patch a version string into the query body (here 'ImageWriter Emulator Version 1.3') so the DEVICE compares ITS installed version against the offered one and answers accordingly -- the decision is made on the printer, not the host. (3) WRITE the query to the printer (PWrite, eofbyte set on the last chunk) while keeping a read posted (the pap_print_session keepalive). (4) READ the reply (PRead) and spin on the papBusy sentinel until it completes. (5) PARSE the first reply byte as the decision token: here '0' => the device wants the download (its version is older/absent), '1' (any non-'0') => skip (newer/present). The same shape detects a spooler (the Namer's cls: a spooler's reply does not begin with 'false'). The query is a tiny program the device RUNS; the answer is a printed token the host reads.

## DATA MODEL
the query = a static PostScript byte string with an embeddable version field (em_ver, patched in place from a version found by scanning the emulator file's first block). pwrite_pblk{PWrite, buflen, bufptr=query, eofbyte=1}; pread_pblk{PRead, bufptr=readbuff}; the reply token = readbuff[0] (compared to '0'). papBusy = $08ff sentinel. The Adobe markers: %%?BeginProcSetQuery / == flush / %%?EndProcSetQuery / %%EOF.

## INVARIANTS
- THE DEVICE DECIDES: the query is a PROGRAM the printer executes; the host only reads the printed token -- version/capability logic lives in the PostScript, so a smarter device answers more precisely (the embedded-version compare is done printer-side). [channel: output (the reply token)]
- REPLY IS A SINGLE '=='-FLUSHED TOKEN: the answer is a flushed PostScript '==' output; the caller reads the first byte(s) and tests against an expected glyph ('0'/'1', or the 'false' prefix for spooler-detect). [channel: record-layout (reply prefix)]
- EMBED-THEN-COMPARE: a version string is patched into the query before sending so the printer compares installed-vs-offered (the host need not know the installed version). [channel: input (embedded version)]
- WRITE-WITH-EOF THEN READ-TO-COMPLETION: the query is written with eofbyte on the last chunk, then the reply is read and the papBusy sentinel spun to completion before parsing. [channel: side-effect ordering]

## IMPROVEMENT
none

## EVIDENCE
emulator.aii cfe/try_dnload: scan writebuff (the IWEm file's 1st block) for em_ver, copy the version numerals into em_ver+8/+9 (patch the query); osd status dialog; stp/otp; `pwrite_pblk.buflen=emqueryL/bufptr=emquery/eofbyte=1`; rfpE/wtp; rfp; `cfe1 lda pread_pblk.result/cmp #PapBusy/beq cfe1`; `lda readbuff/and #$ff/cmp #'0'/bne cfe2`(present, skip) else dte(download). emquery = the '%!PS-Adobe-2.0 Query / %%?BeginProcSetQuery IWEm 1 1 / /Ver (ImageWriter Emulator Version 1.3) def / ... gt ... {0}{1} ifelse == flush / %%?EndProcSetQuery / %%EOF' (the 6/20/91 Wes Johnson version-comparing query). Cross-ref the Namer rename.aii cls spooler-query (same shape, tests 'false').

## PROVENANCE
Michael V. Stein (the query plumbing), Wes Johnson (the 6/20/91 version-comparing IWEm query). occ. 1 (NEW; the PostScript capability-query round-trip; RESOLVES the Namer pap_print_session spooler-detect sub-behavior).
