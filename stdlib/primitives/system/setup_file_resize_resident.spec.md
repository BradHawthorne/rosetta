# prim.system.setup_file_resize_resident — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.setup_file_resize_resident`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> Owned-redrawn distillation (GS/OS 6.0.1 SetupFiles). No Apple code copied.

**TAGS:** `{level: kernel, form: asm}` · domain `system`
**improvement:** none (a faithful, clever memory-economy lifecycle).

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. The IIgs SETUP-file lifecycle for an INIT that must
**leave a small permanent footprint resident but free its transient install code**. QuickConsole `main` + `GQuit`
exit convention:

- **Run-once at boot**: `main` is called once when the SETUP file loads (NOT per OS call). It does
  version-check → install → and then, instead of unloading entirely, **shrinks its own memory handle** so only the
  resident patch code (the `entry_patch`/`DECBusy`/`ForceUnlock` entry points the OS now JSLs into) survives, and
  the one-time install machinery (`get_console_entry`, `patch_os`, `main`) is reclaimed.
- **`resize_handle`** is the mechanism: `FindHandle(own-address)` to locate the block that contains the running
  code, **unlock** the handle, `SetHandleSize(new_size)` where `new_size = resize_handle - go_main` (i.e. keep only
  the bytes from the entry point up to the resize routine — the resident half), then **re-lock**. Interrupts are
  disabled (`sei`) across the resize because the OS may call the resident patch at interrupt time.
- **Exit via the GQuit unload flag**: the failure / wrong-version paths set the **unload flag** at stack offset 4
  (`lda #1 / sta 4,s`) so GQuit purges the whole SETUP file; the success path falls through to `resize_handle`
  (keep the resident remnant) — a SETUP file signals "purge me" vs "keep my remnant" through that one stack flag.

**INVARIANTS (full):**
- (i1) **The SETUP file is its own loader** — `main` runs once at load, not per call; the resident code is reached
  only by the vectors/splices it installed.
- (i2) **Self-locate via FindHandle(own-PC)** — the code finds the handle that contains itself by pushing its own
  address and calling FindHandle (the relocatable-block self-location idiom; sibling of
  `prim.io.return_addr_self_locate`).
- (i3) **Unlock → SetHandleSize → re-lock, under `sei`** — the handle must be unlocked to resize and re-locked
  after (the resident code must stay locked because the OS JSLs into it); the resize runs with interrupts off
  because the resident patch can fire from an IRQ.
- (i4) **`new_size = resize_handle - go_main`** — the kept size is computed at assembly time as the byte span of
  the resident half (entry point `go_main`/`entry_patch` up to the `resize_handle` routine); everything after is
  freed.
- (i5) **The GQuit unload flag at `4,s`** — set to 1 to request purge (version/install failure), left alone to
  keep the remnant (success). This is the documented SETUP-file→GQuit handshake.

**LAYER-2 impl `{kernel, asm}`** — `system/setup_file_resize_resident.macros.asm` (on demand): FindHandle(self)
→ unlock → SetHandleSize(span) → relock under sei + the GQuit `4,s` flag set/clear convention.

**PROVENANCE:** Rob Turner + Greg Branche (GAB), Apple 1989-90.

---

## PROVENANCE
SetupFiles - Branche/Turner/Harrington/Day/Seitz (Apple 1986-92). Owned-redrawn.
