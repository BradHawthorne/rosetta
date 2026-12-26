# prim.io.firmware_id_probe -- CANONICAL SPEC (firmware-entry ROM/machine version probe + version-keyed behavior)

**CANONICAL PRIMITIVE:** `prim.io.firmware_id_probe`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of CloseView GS (Don J. Brady 1989-91). Owned-redrawn.
> Determine the machine/ROM version by calling the firmware ID routine through the MiscTool firmware-entry gate
> (a controlled bank-switch into ROM and back), then KEY version-sensitive behavior (here: the absolute ROM
> addresses of the cursor draw routines, which differ ROM1 vs ROM3) off the returned version word.

## ALGORITHM (language-neutral, owned-redrawn)

1. Build the firmware-entry frame: push result space + the A/X/Y the firmware routine wants + the firmware routine
   selector (the ID routine address $FE1F), and call the MiscTool firmware-entry gate (_FWEntry). The gate sets
   the machine into the firmware bank/state, jsr's the routine, and restores -- returning the version in A.
2. STORE the version (here ROMVersion in {1,3}).
3. KEY behavior off it: at every version-sensitive site, branch on the stored version to the version-correct
   constant (e.g. ROM1 DrawCursor=$FE40C3 vs ROM3=$FE53A7); an unrecognized version takes a graceful default
   (abort the magnified-cursor path).

## DATA MODEL

- The firmware-entry gate (_FWEntry): a controlled jsr-into-ROM with register marshalling.
- The ID routine selector ($FE1F).
- The version word + a small version->behavior table (the ROM1/ROM3 routine addresses).

## INVARIANTS

- I1: the version is read ONCE at init and cached (not re-probed per draw). (oracle: side-effect)
- I2: every version-keyed site has a default for an unknown version (graceful, never a wild jml). (oracle: output)
- I3: the firmware-entry gate marshals A/X/Y and restores machine state. (unchecked: ROM-internal, asserted by the gate contract)

## EVIDENCE

GetROMVersion (the _FWEntry IDROUTINE $FE1F frame returning the version). MyDrawCursor/MyUnDrawCursor (the
ROM-version branch to ROM1 $FE40C3/$FE41D8 vs ROM3 $FE53A7/$FE54CA, with an abort default). owned-redrawn, MODE-S.

## PROVENANCE

GS/OS 6.0.1 CloseView GS Patches.aii (Don J. Brady 1989-91). (C) Apple 1989-1992. occ. 1 (cross-refs
prim.io.firmware_native_bridge). MODE-S; owned-redrawn.
