# prim.io.feature_table_with_probe -- CANONICAL SPEC (per-selector capability VALUE table with a runtime-probed exception)

**CANONICAL PRIMITIVE:** `prim.io.feature_table_with_probe`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `io/`

> MODE-S distillation of the AppleCDSC driver. Owned-redrawn.
> A device answers a GetFeatures(selector) query by returning a TYPED VALUE per selector (e.g. max-step value, does-eject=1, does-lock=1, audio-unit-mask), looked up in a static feature table -- EXCEPT one or more selectors whose answer depends on the actual hardware, resolved by a runtime device probe instead of a table constant.

## ALGORITHM (language-neutral, owned-redrawn)
1. index = selector*4 (the long-table stride); bounds-check vs MaxFeature -> BadSelector ($2609) if out of range.
2. if the selector is a PROBED feature (here mcFVolume=9): issue a device Inquiry (canned_scsi_passthru_block, code $12), compare the returned ID string to a known signature (the new CD+ player); return 1 if it matches (volume control supported), 0 otherwise.
3. else: return the static FeatureTbl[index] long (e.g. mcFTypes=5 = frames|times|chapters mask, mcFEject=1, mcFLock=1, mcFStep=0).

## DATA MODEL
- FeatureTbl: long[MaxFeature], one typed value per feature selector.
- the probed-feature set (selectors resolved by hardware query) + the signature to match.
- the selector vocabulary {mcFTypes, mcFStep, mcFRecord, mcFVideo, mcFEject, mcFLock, mcFVDisplay, mcFVolume, ...}.

## INVARIANTS
- a feature returns a VALUE (a typed long), not merely a yes/no bit -- richer than a capability bitmap.
- out-of-range selectors return BadSelector (the bound is MaxFeature).
- a PROBED feature is resolved by a live device query (Inquiry-string match), so the SAME driver reports correctly for hardware variants (old vs new CD drive).
- the table is the authoritative capability declaration; the probe is the exception for hardware-dependent features.

## EVIDENCE
MCGetFeatures at AppleCDSC.aii ~1712-1810: `Selector*4`/`cpx #MaxFeature`/`bcs ->BadSelector`, the `cmp #36`(mcFVolume*4) special-case doing `_DStatusGS InqDataBlk` + the InqIDString compare loop, and the FeatureTbl longs (mcFTypes=5, mcFEject=1, mcFLock=1). History: 'D23 mcFVolume will return 0=old CD drive, 1=new CD drive'.

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl AppleCDSC.aii -- Dan Hitchens (DDH), 1990. (C) Apple 1989,1990. occ. 1.

---
