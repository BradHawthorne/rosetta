# prim.loader.binary_version_fingerprint — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.loader.binary_version_fingerprint`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `loader/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.loader.binary_version_fingerprint - CANONICAL SPEC (identify a known binary's VERSION by its load-header values)

**CANONICAL PRIMITIVE:** prim.loader.binary_version_fingerprint
**TAGS:** {level: structural, form: spec-only}  DOMAIN: loader/

> MODE-S distillation of the GS/OS 6.0.1 Installer System:Start fingerprinting (CheckTheFile + the Finder 1.0..1.3 ByteCnt/Length signature table). Owned-redrawn. How a deploy engine identifies WHICH version of a versionless binary is installed, by reading well-known fields of its load-file header. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The deploy engine must decide what the installed System:Start file actually IS (a launcher? an old Finder-as-Start? a SetStart?) because that determines the deploy plan. The file carries no version field, so it is FINGERPRINTED:

1. Read the first page ($100 bytes) of the load file (its OMF-ish header).
2. NAME fingerprint: follow the header's DispName offset to the embedded LoadName field and compare it (10 bytes) against known names ('Finder    ', 'SetStart  '). A name match identifies the program directly.
3. VALUE fingerprint: if the name does not match, read the header's ByteCnt (segment size, offset $00) and Length (memory requirement, offset $08) and compare the (ByteCnt, Length) PAIR against a table of known-version signatures: Finder V1.0/1.1 = ($0111, $00A6); V1.2 = ($E42B, $DF15); V1.2-French = ($E5BC, $E067); V1.3 = ($025E, $0215). A pair match identifies the exact version.
4. The identification drives the deploy verdict (an old/unknown Finder => install the new Start+Finder+SetStart; a current SetStart => update only; etc.).

The fingerprint is a parallel {field-offset -> expected-value} table match (like a format-signature probe) but the fields are an executable's load-header values + its embedded name, identifying VERSION not format.

## DATA MODEL

- the load-file header fields: ByteCnt @ $00 (long), Length @ $08 (long), DispName @ $28 (word offset to LoadName).
- the LoadName: a fixed 10-byte program name field.
- the version-signature table: {programName | (ByteCnt, Length) pair} per known version.

## INVARIANTS

- the fingerprint reads ONLY the header (first page); it never loads/runs the binary (a passive, safe probe).
- a NAME match is authoritative (identifies the program); a VALUE-pair match identifies a specific historical version.
- an UNRECOGNIZED file (no name + no pair match) defaults to the conservative deploy plan (treat as needing the new files) - never a wrong-version assumption.
- the (ByteCnt, Length) pair is a STABLE fingerprint of a built binary (it changes per build/version), used as a version oracle when no version field exists.

## EVIDENCE

Install.asm CheckTheFile: the DispName-offset deref to LoadName; CheckLoop1/Check4SetStart comparing 10 bytes vs Finder/SetStartFlnm; Check4Old reading ByteCnt(#$00)+Length(#$08) into A/X then the NextVersion* cmp ladder against the four (ByteCnt,Length) Finder-version pairs; the Update1or3/UpdateSetStart branches the identification drives.

## PROVENANCE

GS/OS 6.0.1 Installer version fingerprint - Ron Lichty. (C) Apple 1987-1993. occ.1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) - ON DEMAND

spec-only: the header-field fingerprint + the version-signature-table match are frozen. A consumer's version gate instantiates {read-header, name-then-value-pair fingerprint, conservative-default-on-unknown} with its own component signatures.
