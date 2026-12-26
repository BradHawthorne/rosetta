# prim.loader.omf_segheader — CANONICAL SPEC (OMF v2.1 segment-header decode: the S16 load contract)

**CANONICAL PRIMITIVE:** `prim.loader.omf_segheader`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `loader/`

> MODE-S source-input distillation of the GS/OS 6.0.1 System Loader Loader.Equates. Owned-redrawn.

## ALGORITHM (language-neutral)

Parse one OMF (Object Module Format, v2.1) load-segment header at a given file mark. The header is a fixed prefix followed by two variable name fields; the body (the LCONST + relocation-dictionary stream) begins at the DispData byte offset carried IN the header (self-describing displacement), so a parser seeks header-start + DispData to reach segment data and header-start + DispName to reach the names. Seg KIND is a 16-bit word: low 5 bits = base kind (Code=$00, Data=$01, JumpTable=$02, Pathname=$04, Library=$08, Init=$10, DirectPage/Stack=$12), high bits = attribute flags (BankRel/Skip/Reload/AbsBank/NoSpecial/PositionIndep/Private/Dynamic). NumSex selects byte order. Align/Org/BankSize drive the Memory-Manager allocation (alignment + bank constraints derived from the kind/attr bits). OMF version != 2 is rejected (BadOMF $1102).

## DATA MODEL

SegmentHeader (owned-redrawn names): byteCount(L), resSpace(L), length(L), oldKind(b), labLen(b), numLen(b), version(b), bankSize(L), kind(W), org(L), align(L), numSex(b), lcBank(b), segNum(W), entry(L), dispName(W), dispData(W) then variable loadName[10]+segName. In: load-file ref + mark. Out: a decoded header view + the byte offsets (dispData, dispName); derived MM attributes from kind+attr.

## INVARIANTS

- version field MUST equal 2 (OMF v2.1) or the segment is rejected with BadOMF ($1102) — the load contract's format gate.
- dispData/dispName are displacements FROM the segment-header start; the body is never assumed adjacent to the fixed prefix.
- the low 5 bits of kind are the segment KIND; higher bits are attributes — masked separately (kind_only $001F), never conflated.
- reserved/undefined header fields are preserved verbatim across a re-emit (additive-never-subtractive).

## EVIDENCE

Loader.Equates SegmentHeader/SegHeaderEntry Records + segment-kind/attr equates; Relocation.a/Segments.a consume DispData/Kind/Org/Align exactly as specified. Cross-checked against the public OMF v2.1 spec shape.

## PROVENANCE

GS/OS 6.0.1 System Loader, Loader.Equates — Greg Branche / Lou Infeld. (c) Apple 1986-1992. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

c (cciigs) parser on demand (the natural S16 load form).
