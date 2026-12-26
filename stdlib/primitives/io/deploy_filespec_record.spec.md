# prim.io.deploy_filespec_record — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.deploy_filespec_record`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.deploy_filespec_record - CANONICAL SPEC (the compiled deploy-instruction record: a policy-flag word + match gate + src/dst + separator)

**CANONICAL PRIMITIVE:** prim.io.deploy_filespec_record
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> Distillation of the GS/OS 6.0.1 Installer FileSpecField (the Installer FileSpecField + the rInstallScript resource). Owned-redrawn. The self-describing, separator-delimited record that encodes ONE deploy operation as data: a policy word + match criteria + a length-prefixed source path + a length-prefixed destination path. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A deploy job is a STREAM of fixed-prefix variable-tail FileSpec records, each one deploy operation, the stream terminated by a doubled field-separator. Each record:

- a fixed 16-byte HEAD: {FlagsWord(16b policy), FileType(16b), AuxType(32b), CreationDate(16b ProDOS), CreationTime(16b ProDOS), SourceSize(32b, filled in by the space pass)} at offsets $00/$02/$04/$08/$0A/$0C; the path area starts at $10.
- a length-word-prefixed SOURCE pathname (a GS/OS class-1 input string; may be NULL [length 0] for a delete-only op).
- a length-word-prefixed DESTINATION pathname.
- one FIELD-SEPARATOR byte ('~'); two consecutive separators = end of stream.

The FlagsWord is the deploy POLICY, bit-packed:
- bits 15..14 = the 2-bit MODE: 00 Install(delete+copy)/Remove(delete); 01 Install(delete+copy)/Remove(ignore); 10 Install(delete-only)/Remove(delete); 11 Install(delete-only)/Remove(ignore).
- bit B(0): the source is BOOT CODE (write to blocks 0+1, not a file copy).
- bit C(2): the destination's CreationDate/Time MUST MATCH the record's before the op proceeds (a fingerprint gate).
- bit F(?): the destination's FileType/AuxType MUST MATCH (a type gate).
- bit U(3): UPDATE-only - apply only if the destination already exists (never create new).
- bit D(4): DELETE-only-if-OLDER - delete the destination only when its CreationDate/Time is earlier than the record's (a staleness gate).

## DATA MODEL

- offsets: FlagsWord $00, FileTypeWord $02, AuxTypeLWord $04, CreationDate $08, CreationTime $0A, SourceSize $0C, Pathnames $10.
- the on-disk authored form (the rInstallScript resource) is a switch/case opcode {Delete=Flag4, DeleteOld=Flag4+FlagD, Install=Flag2, Update=Flag2+FlagU} that compiles to the same record (SourceSize is reserved 0, filled at runtime).
- the in-memory runtime form is identical; the compiler (install_script_compiler) materializes it from text, the resource compiler from rInstallScript.

## INVARIANTS

- EXACTLY ONE mode bit-pair is set per record (the '1'/'2'/'3'/'4' required-flag is mandatory + unique; UpdateFlagWord rejects two).
- a Flag3/Flag4 (delete-only) record has a NULL source path (length 0); SourceSize is 0.
- SourceSize is RESERVED at author time (0) and filled by the space-precompute pass; an authored non-zero is meaningless.
- the stream is terminated by a DOUBLED separator; an append overwrites the first of the two (see script_append_resize).
- match-gate bits (C/F/D) are ADDITIVE constraints: they can only PREVENT a destructive op (delete a newer file, overwrite a mismatched type), never force one - this is the additive-never-subtractive guarantee encoded in the record.

## EVIDENCE

The Installer: the FileSpecField offset equates + the FlagsWord ASCII-art bit map (the (D)(U)(F)(C)(B) columns + the 00/01/10/11 mode table); the *Spec templates (each a dc.b lengthByte / dc.w Flag2 / dc.w fileType / dc.l auxType / dc.l createDateTime / dc.l sourceSize / dc.w len+src / dc.w len+dst / dc.b '~~'); CalculateSpace storing GetInfoUsed into the SourceSize slot; CopyAndDeleteFiles testing each policy bit. The rInstallScript resource: its four cases each emitting the record with the matching key FlagsWord.

## PROVENANCE

GS/OS 6.0.1 Installer - Ron Lichty, Jay Schaffer; ELC/SS amends. (C) Apple 1987-1993. occ.1. No Apple code copied.

## IMPL (LAYER 2) - ON DEMAND

spec-only: the record layout + policy-bit semantics are frozen from source. A deploy-manifest entry instantiates {policy-word, match-gate, src, dst} with its own surfaces; the additive-only constraint maps onto the compat fence.
