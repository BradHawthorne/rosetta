# prim.io.boot_fst_path_resolve - CANONICAL SPEC (GS/OS-leg, boot-medium-aware path selection)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/
OWNED - NO APPLE CODE COPIED. Behavior + contract SPEC re-stated in our own words.

## ALGORITHM (language-neutral)
A system file (here PRINTER.SETUP) must live at a different path depending on WHETHER the machine booted from a local disk or from a network (AppleShare) volume - because the local SYSTEM/DRIVERS folder is read-only / per-user on the network. The routine resolves the correct path at runtime:
  (1) Ask the device dispatcher for the BOOT device name: DInfoGS with dev_num=1 (the boot device). On error, fall back to the LOCAL path.
  (2) Ask for that volume's FST identity: VolumeGS(bootDevName) -> fst_id (+ vol name). On error, fall back to LOCAL.
  (3) BRANCH on the FST id: if fst_id == AppleShare ($000D) -> the NETWORK case; else -> the LOCAL case.
  (4a) NETWORK case: call FSTSpecific(fst_id=$000D, command=GetUserPath(8)) to get a pointer to the user's private prefix string. If the pointer is null -> fall back to LOCAL. Otherwise COPY that pascal-string prefix into a build buffer, APPEND a fixed suffix (':Setup:Printer.Setup'), and FIX UP the destination string's length word to include the appended bytes. The result is the per-user network path.
  (4b) LOCAL case: use a fixed compile-time path ('*/SYSTEM/DRIVERS/Printer.Setup', the '*' = boot-volume prefix).
  (5) Store the resolved path pointer into the Open AND Create AND Close param blocks (so every later file op uses the same resolved path).
The whole routine runs under a stack-carved scratch DP (phd/tsc/sbc #4/tcs/tcd ... restore) for its pointer locals.

## DATA MODEL
- DInfoGS pblock: pcount, dev_num=1 (boot), dev_name out-buffer (len-prefixed, 36-byte).
- VolumeGS pblock: pcount, dev_name in, vol_name out, total/free blocks, fst_id:word out.
- FSTSpecific GetUserPath pblock: pcount=3, fst_id=$000D, command=8, prefix_ptr:long result.
- the build buffer: a len-word + ~52 bytes (network prefix + ':Setup:Printer.Setup'); the suffix is a counted literal whose length is added to the dest length word.
- AppleShare FST id = $000D (the branch constant).

## INVARIANTS
1. BOOT DEVICE IS dev_num 1: the DInfo dev_num=1 convention identifies the boot device; the path decision keys off the BOOT volume, not the current prefix. [BAK 8/16/91: 'if AppleShare FST is the boot FST, the path is {GetUserPath}:Printer.Setup'.]
2. EVERY ERROR FALLS BACK TO LOCAL: a DInfo error, a Volume error, a non-AppleShare FST, a FSTSpecific error, OR a null prefix pointer ALL drop through to the local fixed path - the network path is taken ONLY when every step succeeds AND the FST is AppleShare. (graceful degrade; never wedge on a path probe.)
3. APPEND PRESERVES THE PASCAL LENGTH: after copying the prefix and appending the suffix, the destination string's length word is incremented by exactly the suffix byte count - the built string stays a valid counted string.
4. ONE RESOLUTION, MANY USERS: the resolved pointer is written into all of {Open, Create, Close} param blocks so the file is opened, created, and closed at the same path - no re-resolution drift between ops.

## EVIDENCE
- dco: DInfoGS(dev_num 1) -> VolumeGS -> `lda dco_FSTid / cmp #$000D / beq isnetwork` -> FSTSpecific(GetUserPath) -> copy prefix + append ':Setup:Printer.Setup' + adjust the length word; the islocal branch sets PPathLocal '*/SYSTEM/DRIVERS/Printer.Setup'.
- the bcs-to-islocal on EVERY GS/OS call (DInfo, Volume, FSTSpecific) + the null-pointer test = invariant 2.
- the dated BAK 8/16/91 history comment names the exact network-path rule.

## PROVENANCE
Tim Harrington (TGH) + Scott Kuechle (orig 1.0); Monte V. Stein (MVS); Brian Kowalski (BAK); Michael V. Stein; (C) Apple 1988-1992. MODE-S owned-redrawn. occ. 1.
