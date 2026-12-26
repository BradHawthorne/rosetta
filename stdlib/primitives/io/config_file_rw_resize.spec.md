# prim.io.config_file_rw_resize — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.config_file_rw_resize`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
READ: GetEOF the file -> length; if 0 => 'no data' (empty config). NewHandle exactly length bytes; set the read parm-block buffer to the deref'd handle; Read the whole file into it. WRITE: ensure the file is sized to the payload (SetEOF to the new length), reset the file MARK (Set-Mark) to 0, then Write the payload; on grow, SetHandleSize the in-memory handle first. The file holds EXACTLY one record; resize is two-sided (file EOF + handle size) so reads/writes are whole-blob with no slack.

## DATA MODEL
eofParms{refnum,->len(long)}; readParms{refnum,->buff,count,xfer}; set_eof_parms{refnum, base=0, displacement=len}. The handle is NewHandle(len) locked-noCross.

## INVARIANTS
- EMPTY EOF == NO CONFIG: a zero-length file is the clean 'unset' state (here = boot to Finder), not an error. [channel: output (len==0 path)]
- WHOLE-BLOB I/O: the file is read/written in one piece sized to EOF; the handle is grown/shrunk to match so there is no stale tail. [channel: record-layout (handle size == payload)]
- WRITE = SetEOF THEN reset-MARK THEN write: truncating/extending the file precedes repositioning and writing so the payload defines the file exactly. [channel: side-effect ordering]

## EVIDENCE
loadResource.aii: GetEOF ($2019) -> file_length; ora file_length beq no_data; NewHandle file_length; Read ($2012). selectItem: SetEOF ($2018 set_eof_parms) then reset mark ($2016) then Write ($2013). finderItem: SetEOF to clear (back to Finder). SetHandleSize to grow/shrink the handle around it.

## PROVENANCE
Greg Branche / Darryl Lovato. occ. 1 (NEW; the single-record config-file idiom).
