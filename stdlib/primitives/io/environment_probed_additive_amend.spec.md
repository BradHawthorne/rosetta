# prim.io.environment_probed_additive_amend — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.environment_probed_additive_amend`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.environment_probed_additive_amend - CANONICAL SPEC (probe the environment, conditionally APPEND a deploy instruction)

**CANONICAL PRIMITIVE:** prim.io.environment_probed_additive_amend
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Installer Easy-Update Amendments engine (StandardUpdateSub/Amendments + AmendScript). Owned-redrawn. THE additive-deploy mechanism: a base deploy script is AMENDED at runtime by probing the live hardware/software environment and, for each detected feature, APPENDING the deploy instruction that installs the matching component. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A base 'standard update' deploy script is loaded (from a resource). Before executing it, the engine runs an ENVIRONMENT-PROBE LADDER; each rung is {a probe predicate, a deploy-instruction template}, and a TRUE predicate AMENDS the script by appending its template:

- FILE-EXISTS probe: Get_File_Info on a known path (e.g. System:FSTs:AppleShare.FST) -> present => append the dependent components (CDEVs:Network, EasyMount). [the 'this feature is already configured' probe]
- HARDWARE probe by DIB: walk the device list, identify a drive by DIB ID+subtype (a UniDisk3.5) WITHOUT SmartPort calls -> present => append the UniDisk driver.
- HARDWARE probe by capability flag: a SCSI card flag, an enhanced-//e gate -> present => append the SCSI driver pair.
- PERSISTENT-SETTING probe: a Battery-RAM byte (a Max RAM disk) -> present => append the RAM5 driver.
- VERSION/CONTENT probe: read the current System:Start file header, fingerprint it (binary_version_fingerprint) -> an old Finder / a SetStart / no SYSTEM folder => choose among {install Start+Finder+SetStart, update only, install Finder-as-Start for an 800K disk}.
- CAPACITY probe: the target volume's total blocks (800K vs >=1meg) => gate FastFonts + the Finder-as-Start vs full-install choice.

Each amend = AmendScript(template): resize the in-memory script handle by the template's length (minus one, to overwrite the stream's first terminating separator), compact memory, then append the template's FileSpec bytes at the end-1 so the doubled-separator terminator is preserved. The probes are INDEPENDENT + ORDERED; later probes can reconverge (e.g. the SetStart CDEV is updated-or-installed depending on flags set by earlier probes).

## DATA MODEL

- the probe ladder: {predicate, FileSpec template} pairs (the *Spec templates: StartSpec/FinderSpec/SCSISpec/AppleShareSpec/AppleTalkSpec/UniDiskSpec/RAM5Spec/FastFontStartSpec/FinderAsStartSpec).
- the runtime script handle (resizable) + its locked dereferenced pointer (GetScriptPtr).
- the mutable policy slots inside templates (SetStartFlag = Flag2 vs Flag2+FlagU, chosen by an earlier probe).

## INVARIANTS

- an amend is purely ADDITIVE: it only APPENDS a deploy instruction; it never removes or rewrites an existing one (the base script + every prior amend stay intact). This is the additive-never-subtractive guarantee at the deploy level.
- a probe that fails (feature absent) appends NOTHING (a missing feature => no install, never an error).
- the append preserves the doubled-separator stream terminator (resize by len-1, overwrite the first '~').
- probes that depend on a feature's presence (AppleShare => skip the AppleTalk probe) short-circuit correctly (mutually-exclusive features).
- a template's policy flag may be MUTATED by an earlier probe before append (install vs update), but the record SHAPE is invariant.

## EVIDENCE

Install.asm Amendments: the documented probe list (Start/Finder/FastFonts/UniDisk/SCSI/AppleShare-or-AppleTalk); each Check4* doing a Get_File_Info / DIB-walk / BRAM-read / card-flag test then jsr AmendScript; AmendScript's SetHandleSize(+len-1) / CompactMem / GetScriptPtr / AppendLoop overwriting the first of the '~~'; the SetStartFlag = #Flag2 vs #Flag2+FlagU mutation by Update1or3/InstallSetStart; the AppleShare-found => bra Check4AppleTalkdone short-circuit; the VolTotalBlocks 800K-vs-1meg capacity gates.

## PROVENANCE

GS/OS 6.0.1 Installer Easy-Update - Ron Lichty (the engine), ELC (the 1991 FastFonts/AppleShare/EliminateDuplicates amends), SS (the 1993 RAM5 amend). (C) Apple 1987-1993. occ.1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) - ON DEMAND

spec-only: the probe-then-additively-append discipline is frozen.
