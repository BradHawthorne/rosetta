# prim.io.hook_vector_rom_image — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.hook_vector_rom_image`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** Make every primitive disk operation INTERCEPTABLE by routing
each through an indirect HOOK in RAM rather than calling it directly. The card's zero page holds a table of
`JMP abs` hooks (RdAddrHook, ReadDataHook, WriteDataHook, SeekHook, FormatHook, WriteTrackHook, VerifyHook,
VectorHook, ResetHook) initialized from a ROM image (`HookInitTbl`) at bringup. Every op (`GetAddr`→RdAddrHook,
`ReadData`→ReadDataHook, etc.) jumps THROUGH its hook, so a control command (`DoResetHooks`/the GS setHook
control codes) can replace any op with a patched/instrumented version and `DoResetHooks` restores the ROM
defaults. The whole zero-page (variables + hooks + GCR mark constants `MarkInitTbl`) is a ROM IMAGE
(`Zero_Page_Init_Data`) copied into card RAM at init — so the card's working state is a redrawable snapshot,
and the hook table within it is the patch surface.

**DATA MODEL.** the 9 `*Hook` ZP cells (each `JMP abs` = $4C + addr), `HookInitTbl` (the ROM defaults),
`MarkInitTbl` (the GCR mark/sync constants, also patchable via DoResetMarks), `Zero_Page_Init_Data` (the whole
ZP ROM image), `VectorHook` (the command-dispatch hook = the mailbox's dispatch point).

**INVARIANTS.**
- every interceptable op goes THROUGH its hook (an indirect JMP), never a direct call — that indirection IS the
  patch point.
- the hooks are initialized from a ROM image at bringup and restorable (`DoResetHooks`) — patches are additive
  and revertible, never destructive to the ROM defaults.
- the GCR marks (address/data/sync/bitslip) are ALSO a patchable RAM image (`afdmtab`/`datamarks`/etc. via
  DoResetMarks) — even the on-disk format constants are interceptable.
- the whole ZP is a ROM→RAM snapshot (length-asserted equal to the template) — the working state is a
  redrawable image, the cold-start source of truth.

**EVIDENCE.** ZPageInit.aii `Zero_Page_Init_Data`/`HookInitTbl`/`MarkInitTbl`; ReadWriteData.aii
`GetAddr`/`ReadData`/`WriteData` (each `jmp *Hook`); StatusControl.aii `DoResetHooks`/`DoResetMarks` + the
`cctable` setHook/resetHook/setMark/resetMark slots; Reset.Init.Idle.aii `InitZeroPag`.

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
