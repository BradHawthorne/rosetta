# prim.patch.version_gated_runtime_patch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.patch.version_gated_runtime_patch`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `patch/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 GS.OS/SetupFiles). No Apple code copied.

**TAGS:** `{level: kernel, form: asm}` · domain `patch`
**improvement:** `bugfix-encoded` — ConsPatch's entire reason to exist is to FIX a shipped 6.0 console-driver
bug (a `lda #<char_out` that should have been `lda #<cout_1`, leaving the COut/KeyIn vectors mis-pointed). The
patch IS the fix; we should ship the fixed driver and retire the runtime patch (own-to-improve).

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. A boot-time SETUP file that **patches a bug in the
already-loaded GS/OS / driver image in RAM**, but ONLY after a *four-stage defensive gate* proves it is looking at
the exact buggy build — so the patch is idempotent, version-safe, and self-disabling on any image it does not
recognize. The canonical sequence (ConsPatch is the type specimen; QuickConsole's `patch_os` is the second
witness):

1. **IDENTIFY the target** — locate the live module by its public handle/device/vector, NOT by a hard address:
   `GetDevNumber(".CONSOLE")` → `DInfo` to read its `version`. If the device is absent → silently skip (no error
   to the user).
2. **VERSION-GATE** — compare the read version to the EXACT buggy version constant (`patch_version=$3020`). If it
   is any other version (older already-fixed, or newer) → **skip without patching**. The patch refuses to touch a
   build it was not written for. (QuickConsole additionally gates on a whole *characteristics* word, slot==fake-3,
   unit==1, devID, AND an OS-version `$0303` check — same principle, more keys.)
3. **VERIFY THE FOOTPRINT** — before writing, read the live bytes AT the patch site and assert they still hold the
   KNOWN-BUGGY pattern (ConsPatch: the two `lda #<char_out`/`lda #<read_key` immediates at fixed offsets from the
   driver base still compute to `$0a3d`/`$155e`; QuickConsole: `patch_check1=$3A22`, the INC/DEC-busy JSLs, the
   ForceUnlock JSL, the `JSR Signal_dispatch`, and the `$2BAB` return-code are ALL still byte-present). **Any
   mismatch → abort, restore nothing, leave the image untouched.** This is the load-bearing safety property: the
   patch will not corrupt an image whose layout has drifted from what it was authored against.
4. **APPLY + STAMP** — only with all gates green, write the corrected bytes (ConsPatch fixes both the in-driver
   immediate AND the live vector copy, low byte then bank byte), then **bump the stored version constant**
   (`new_version=$3030`) in the module's DIB so a second run of the SAME patch version-gates OUT (idempotency by
   self-stamping). Clean up: close any device opened, restore the caller's carry, RTL.

**INVARIANTS (full):**
- (i1) **Locate-by-identity, never by raw address** — the patch finds its target via GetDevNumber/DInfo (the
  driver may relocate); the base address is then DERIVED by subtracting a known intra-module offset from a live
  vector (`statList.cOutVector - cout_addr` = driver base). Hard `equ` offsets are RELATIVE to that derived base.
- (i2) **The version-gate is two-sided** — skip if version < buggy (already fixed) AND if version ≠ buggy. Never
  "patch if older"; the patch knows exactly one build.
- (i3) **Footprint-verify is mandatory and is the abort gate** — read the target bytes, compute the expected
  signature, and BNE→skip on any mismatch. (ConsPatch verifies TWO immediates; QuickConsole verifies ~7 distinct
  sites.) No write happens against an unverified footprint.
- (i4) **Self-stamp for idempotency** — after patching, write a NEW version number into the module so the same
  SETUP file run twice is a no-op the second time (the gate at i2 now fails).
- (i5) **Fail-silent, not fail-loud** — a missing device / wrong version / drifted footprint produces NO user
  error (at most a `SysBeep` in ConsPatch's `skip_it`); the system boots normally unpatched. A SETUP file must
  never wedge the boot.
- (i6) **Patch BOTH the executable copy AND any cached vector** — ConsPatch fixes the immediate operand inside the
  driver's `remove_trap` routine AND the live COut/KeyIn vector words, because the buggy immediate had already been
  used to seed the vectors at driver init.
- (i7) (QuickConsole witness) **Bracket LC-image writes with the bank-select + state-register save/restore** —
  patching code that lives in the language card requires `$C08B` (read/write-enable LC RAM bank 1) ×2 and a
  save/restore of `$C068` (the state register); see `altzp_lc_bank_trampoline` (occ-bump).

**LAYER-2 impl `{kernel, asm}`** — `patch/version_gated_runtime_patch.macros.asm` (on demand): a macro that takes
{locate-callback, version-const, footprint-table {offset, expected}, patch-table {offset, newbytes}, stamp
{offset, newversion}} and emits the locate→gate→verify→apply→stamp→cleanup ladder with the fail-silent exits.

**PROVENANCE:** Greg Branche (GAB), Apple Computer 1992 (ConsPatch); Rob Turner + GAB 1989-90 (QuickConsole
`patch_os` second witness).

---

## PROVENANCE
SetupFiles - Branche/Turner/Harrington/Day/Seitz (Apple 1986-92). MODE-S owned-redrawn. occ. 1.
