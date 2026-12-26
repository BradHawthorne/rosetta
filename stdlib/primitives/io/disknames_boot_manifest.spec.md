# prim.io.disknames_boot_manifest — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.disknames_boot_manifest`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.disknames_boot_manifest - CANONICAL SPEC (the protected-volume name manifest + case-insensitive membership guard)

**CANONICAL PRIMITIVE:** prim.io.disknames_boot_manifest
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Installer rDiskNames resource + DiskNamesTest + the PreventBoot flag. Owned-redrawn. A data-described list of volume names the deploy engine must recognize (the installer's own distribution disks / the boot volume) so it can guard against installing onto a protected target. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

1. THE MANIFEST: a resource (rDiskNames) = {count:word, then count length-word-prefixed volume-name strings} (FirstDisk..FifthDisk). It is authored data carried with the installer.
2. THE MEMBERSHIP TEST (DiskNamesTest): given the current target volume name, walk the manifest; for each entry compare it CASE-INSENSITIVELY against the target. The compare tolerates a TRAILING SEPARATOR on the target (a target 'MyDisk:' matches a manifest 'MyDisk' by checking the extra char is the separator). A match => the target is a protected/source volume.
3. THE PREVENT-BOOT POLICY: independently, a script carries a PreventBoot flag (the 4th header flag 'B', ScriptFlagPrvtBoot); BootVolTest detects whether the target is the running boot volume. Together they let the engine REFUSE to install onto the boot disk / a source disk when the script forbids it (bPreventBoot).

The manifest + the test are the deploy guard-rail: identify protected targets by name, refuse the deploy when policy says so.

## DATA MODEL

- rDiskNames: {count:word, [{len:word, chars[]}] x count}.
- the target volume name (a length-prefixed string).
- the script's PreventBoot flag (ScriptFlagPrvtBoot @ header offset $12; bPreventBoot bit).

## INVARIANTS

- the name compare is CASE-INSENSITIVE (NoCaseCompare8bit per char).
- a trailing separator on the target is tolerated (a volume name may be presented with or without its ':').
- a manifest miss => the target is NOT protected (the guard only fires on an explicit list hit).
- the PreventBoot policy is a SCRIPT property (per-script), independent of the manifest (a script may forbid boot-disk install regardless of the disk-names list).
- the manifest is authored DATA (a resource), changeable without code (the protected set is data-driven).

## EVIDENCE

Installer.r: type rDiskNames {count + wstring array}; resource rDiskNames(1) {FirstDisk..FifthDisk}. Install.asm/MainSub.asm DiskNamesTest: deref DiskNamesHdl, the count-1 loop, the per-name length compare (with the +1/trailing-separator check) + the NoCaseCompare8bit per-char loop; BootVolTest; the ScriptFlagPrvtBoot/bPreventBoot equates + the @testFlag4 'B' header-flag validate in CompactScript.

## PROVENANCE

GS/OS 6.0.1 Installer rDiskNames/DiskNamesTest - Ron Lichty; the PreventBoot flag (the boot-disk guard). (C) Apple 1987-1993. occ.1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) - ON DEMAND

spec-only: the manifest format + the case-insensitive trailing-separator membership test + the per-script PreventBoot policy are frozen.
