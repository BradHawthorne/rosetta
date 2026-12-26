# prim.io.conditional_deploy_policy — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.conditional_deploy_policy`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.conditional_deploy_policy - CANONICAL SPEC (the deploy-policy evaluator: mode x match-gates -> deploy verdict)

**CANONICAL PRIMITIVE:** prim.io.conditional_deploy_policy
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> Distillation of the GS/OS 6.0.1 Installer deploy executor (CopyAndDeleteFiles + CheckForDFlag + the FlagWord gate cascade). Owned-redrawn. Given a deploy_filespec_record and the live destination state, the policy that decides exactly what op (copy/delete/skip) is performed. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The executor walks the FileSpec stream; for each record it evaluates the FlagsWord against the destination's live Get_File_Info:

1. DIRECTION. A global RemoveFlag selects INSTALL vs REMOVE mode (the same script serves both). 
2. MODE PAIR (bits 15..14):
   - INSTALL: bit15 clear => delete-dest-then-copy-source; bit15 set => delete-only (no copy). 
   - REMOVE: bit14 set => IGNORE (this file is not removed); bit14 clear => delete-dest. 
3. MATCH GATES (only when the op would proceed):
   - C (must-match-creation): the dest's CreationDate/Time MUST equal the record's; mismatch => abort with $0087 (a fingerprint guard against clobbering the wrong file).
   - F (must-match-type): the dest's FileType/AuxType MUST equal the record's; mismatch => abort $0087.
   - U (update-only): proceed ONLY if the destination already EXISTS; a FileNotFound makes the op a no-op (never creates new). 
   - D (delete-if-older): on REMOVE-with-D, delete ONLY if the dest's CreationDate/Time is EARLIER than the record's (a staleness gate); a newer dest is KEPT. On INSTALL, D is ignored.
   - B (boot code): the source is written to blocks 0+1, not copied as a file (see boot_block_install).
4. SELF-COPY GUARD. If the expanded source and destination pathnames are identical, the copy is skipped (treated as already-done) - never copy a file onto itself.
5. REBOOT FLAG. Installing a system file onto the boot disk sets the QuitFlag ReBoot bit (the deploy requires a restart to take effect).

The net deploy verdict per record is a pure function of {direction, mode-pair, the match gates, the live dest state}.

## DATA MODEL

- the FlagsWord bits: mode (15..14), B(0), C(2), F(?), U(3), D(4) - the deploy_filespec_record's policy.
- the live destination: Get_File_Info {exists?, CreationDate/Time, FileType/AuxType, blocks}.
- RemoveFlag (global direction), QuitFlag.ReBoot (deferred-restart bit).

## INVARIANTS

- the match gates (C/F) can only PREVENT an op, never force one - a mismatch aborts, it never overwrites anyway (the additive-safety guarantee).
- D (delete-if-older) NEVER deletes a NEWER destination (staleness, not unconditional removal); D is ignored on INSTALL.
- U (update-only) NEVER creates a file that does not already exist.
- a source==destination op is a no-op (self-copy guard), not an error.
- a delete on a non-existent dest is benign for delete-only/remove modes (the error is swallowed); the executor does not abort a remove because a file is already gone.
- installing a boot-disk system file ALWAYS arms the reboot flag (correctness: the running system must restart to pick up the new files).

## EVIDENCE

The Installer: CopyLoop testing RemoveFlag then the bit14 ignore / the bit15 no-copy; CheckFlagWord/NextFlag's FlagC (date) + FlagF (type) compare-then-$0087-on-mismatch; CheckForDFlag's FlagD compare 'dest older than record => delete, else DontDelete'; the FlagU update-only path (no-create); the BootCode/FlagB blocks-0/1 branch; CompareNames's self-copy skip-to-GetNextField; CheckForReBoot arming the QuitFlag on a boot-disk system install.

## PROVENANCE

GS/OS 6.0.1 Installer deploy executor - Ron Lichty; RDL the reboot-flag cleanup. (C) Apple 1987-1993. occ.1. No Apple code copied.

## IMPL (LAYER 2) - ON DEMAND

spec-only: the policy truth-table is frozen. A deploy executor instantiates {direction, mode-pair, match-gates, self-copy guard, reboot-arm} with its own destination-state probe.
