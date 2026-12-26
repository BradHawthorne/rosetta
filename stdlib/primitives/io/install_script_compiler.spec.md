# prim.io.install_script_compiler — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.install_script_compiler`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.install_script_compiler - CANONICAL SPEC (human-text install script -> compiled deploy-instruction stream)

**CANONICAL PRIMITIVE:** prim.io.install_script_compiler
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> Distillation of the GS/OS 6.0.1 Installer CompactScript engine. Owned-redrawn. How a human-readable, header-flagged, comment-bearing install script is validated + stripped + compiled in place into a dense FileSpec deploy-instruction stream. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Input: a script text {a HEADER (a help block + a flag field + a parent-level digit + a prevent-boot flag), then a source-prefix line, then a sequence of FileSpec text fields and comment lines}. The compiler transforms it IN PLACE (the buffer shrinks; it is never grown) to a pure FileSpec record stream:

1. VALIDATE THE HEADER FLAGS. The flag field is two chars: char1 in {R,X} (R = directory-selection REQUIRED, X = not), char2 in {R,N}. Only {RR,XR,RN,XN} are legal (else $008D). Then an optional 3rd flag = ScriptParentLevel (a digit '0'-'9' selecting which ancestor of the script's own directory is the source-prefix root, or '-' = none, default $FFFF); then an optional 4th flag = PreventBoot ('B'/'b', else $0d0d-terminated). A digit out of 0..9 or a non-B 4th flag is an error.
2. RESOLVE THE SOURCE PREFIX. If ScriptParentLevel is 0-9, walk the script's own filename backward across that many ':' separators to derive the parent directory as the prefix; else if an explicit source-prefix line is present, use it; else default to the volume the installer runs from. The XR/RR header bit chooses CurrentVol vs the user's App directory as the install ROOT.
3. STRIP THE HEADER. RemoveHeader deletes everything up to and including the RETURN past the ScriptHelp's terminating '\\'. ExtractSrcPrefix captures the prefix then deletes the rest of the header so the first FileSpec sits at the buffer start.
4. PER-FIELD COMPILE. For each remaining field: if it begins with the COMMENT char ('*'), seek to the next separator and DELETE the whole field. Else PROCESS it: UpdateFlagWord maps each ASCII flag char to a FlagsWord bit (the '1'/'2'/'3'/'4' mode digit is REQUIRED + exactly-once; B/C/F/U/D are optional booleans), ProcessTypeInfo lexes an optional 4-hex-digit FileType + 8-hex-digit AuxType (Hex2Int/Hex2Long), ProcessDateInfo lexes an optional 'DD MON YYYY HH MM' into the packed ProDOS date+time word (Dec2Int per field + a case-insensitive 2+2 month-name match). A Return ends each optional sub-field.
5. TERMINATE. The compacted stream ends when a zero FlagWord (NoMoreFileSpecs) is hit. If zero FileSpecs were processed, error.

The in-place down-shift (DeleteField moves the tail down over the deleted bytes, tracked against a ReadBufEnd) keeps the whole transform allocation-free.

## DATA MODEL

- the header: ScriptVerField($09), ScriptFlagField($0F: char1+char2), ScriptFlagPrvtBoot($12), the $0d0d flag-end, the '\\' help-end, HighestParent=9.
- the legal flag chars: FlagList = '1234' (required, exactly-one) + 'BCFUD' (optional); FlagBits = the parallel bit-pattern table.
- the month table: 12 x 4-byte 'JAN '..'DEC ' for the case-insensitive 2+2 match.
- ThisFlagWord / ThisFileType / ThisAuxFileType / ThisFileDate / ThisSrcSize: the per-field accumulators.

## INVARIANTS

- EXACTLY ONE required mode flag ('1'-'4') per field; a second sets ReqFlag's hi-bit and errors ($0086).
- the header flag pair MUST be one of {RR,XR,RN,XN}; ScriptParentLevel MUST be 0-9 or absent.
- the transform is IN-PLACE and only ever SHRINKS the buffer (comments + header deleted, fields compacted); the buffer is never grown by the compiler.
- comment fields ('*'-led) are deleted ENTIRELY (whole field to next separator).
- type/date sub-fields are OPTIONAL (a leading Return means absent); their absence is not an error.
- a script that compiles to ZERO FileSpecs is an error (an empty deploy is rejected).

## EVIDENCE

Install.asm CompactScript: the @testFirst2Flags RR/XR/RN/XN validate; @testFlag4 the B-flag case-fold; the ScriptParentLevel digit gate; RemoveHeader's '\\' + SeekPastReturn; ExtractSrcPrefix/ExtractPrefix's FindParentLoop backward ':'-walk; Check4FileSpec's CommentChar('*') delete; UpdateFlagWord's FlagList/RequiredFlag/ReqFlag exactly-one logic; ProcessTypeInfo's Hex2Int/Hex2Long; ProcessDateInfo's Dec2Int + the Months 2+2 case-insensitive match + the day/month<<5/year<<9 / hour<<8/minute pack.

## PROVENANCE

GS/OS 6.0.1 Installer CompactScript - Ron Lichty (the compiler), Jay Schaffer; the flag grammar is the v2 script format. (C) Apple 1987-1993. No Apple code copied.

## IMPL (LAYER 2) - ON DEMAND

spec-only: the script grammar + the in-place-shrink compile discipline are frozen. A deploy-manifest compiler instantiates {validated header flags, prefix resolve, comment strip, per-entry policy/type/date lex}.
