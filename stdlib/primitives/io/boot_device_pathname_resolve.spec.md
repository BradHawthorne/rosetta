# prim.io.boot_device_pathname_resolve — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.boot_device_pathname_resolve`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
(1) DInfoGS on device #1 (the boot device is ALWAYS device 1) -> the boot device name. (2) VolumeGS on that name -> the boot volume + its FST ID. (3) BRANCH on FST ID: if AppleShare ($000D), do an FSTSpecificGS GetUserPath (command 8) to obtain the per-USER folder prefix (network boot => the file lives in the user's network home, not on a shared system volume); else (local boot) use a fixed local prefix (here '*:System:'). (4) SetPrefixGS prefix-8 to the resolved location, then open '8:<datafile>'. The boot-source determines the search root; everything downstream addresses the file via prefix-8.

## DATA MODEL
infoParms{pCount2,dev=1,->nameBuf}; volParms{name,->volBuf,...,fst_id}; fstParms{pCount3, fstID=$000D, cmd=8(GetUserPath), ->prefixPtr}; pfxParms{prefixNum=8, ->prefixPtr}. FST ID $000D = AppleShare.

## INVARIANTS
- BOOT DEVICE IS DEVICE 1 (a fixed GS/OS boot-order fact the resolver relies on). [channel: input constant]
- NETWORK BOOT IS PER-USER, LOCAL BOOT IS PER-VOLUME: the AppleShare branch resolves to the user's folder (GetUserPath), the local branch to *:System: -- the config follows the user on a netboot, the machine on a local boot. [channel: output (resolved prefix)]
- PREFIX-8 IS THE WORKING ANCHOR: the resolved root is installed as prefix-8 and NOT restored here (the caller's prefix bracket owns restoration). [channel: side-effect]

## EVIDENCE
OpenFile.aii: _DInfoGS infoParms (dev 1); _VolumeGS volParms -> fst_id; cmp #$000D bne local_boot; aShare_boot _FSTSpecificGS fstParms (fstID $000D, cmd 8 GetUserPath) -> userPfx; local_boot localPfx wstr '*:System:'; _SetPrefixGS pfxParms (prefix 8); open '8:SetStart.data'.

## PROVENANCE
Greg Branche / Darryl Lovato. occ. 1 (NEW; network-boot-relevant: the local-vs-network boot-source discriminator).
