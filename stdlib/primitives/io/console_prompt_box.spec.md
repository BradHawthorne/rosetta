# prim.io.console_prompt_box — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.console_prompt_box`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 GS.OS/SetupFiles). No Apple code copied.

**TAGS:** `{level: manager, form: spec-only}` · domain `io`
**improvement:** none (a faithful early-boot text UI).

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. From a boot-time INIT (before the desktop exists),
**prompt the user for a line of text via the .CONSOLE driver**, drawing a bordered modal box with MouseText and
reading a length-terminated reply — saving and restoring the SHR display state around it. (ATResponder
`ShowName`/`PrepareConsole`/the `DrawBuff` escape stream.)

- **Open + configure the console**: GetDevNumber(".CONSOLE") → Open → DControl-Reset → set input port
  (fill-char = "ghost space" `$80C9`, cursor mode), set terminators (here Esc `$27` + Return `$13`, an AND-mask),
  wait mode, read mode — via a ladder of `DControl`/SetInputPort calls.
- **Draw the box** (`DrawBuff`, a literal escape-code stream to the driver write call): clear `$0C`, MouseText-on
  `$1B`, set text-port size `$02 x,y,w,h`, GotoXY `$1E x,y`, draw the "OK: ✓ / Esc: Cancel" labels, the underline
  field, the MouseText left/right vertical-bar borders, the `'Please Enter a User Name:'` prompt.
- **SHR save/restore around the read** (the 11B2/15-May-89 fixes): read `$E1C029` (the SHR mode byte), SAVE its
  high bit, **turn SHR off just before the read** (to minimize text garbage over a graphics screen), do the
  console Read, then RESTORE the saved SHR bit. The order (save→set→...→restore) is load-bearing.
- **Terminator-aware read**: after the read, fetch the input parms and inspect the LAST terminator — if it was
  Return `$13`, keep the typed length; if Esc, zero the count (treat as cancel). Persist a non-null reply.
- **Close**: DControl/Close the console on every exit path.

**INVARIANTS (full):**
- (i1) **SHR is saved, forced off across the read, and restored** — and the SAVE must precede the OFF write (11B3
  fix: the original had the order wrong). The high bit of `$E1C029` is the SHR-enable.
- (i2) **The reply is terminator-discriminated** — Return = accept (keep length), Esc = cancel (zero length →
  fall back to `<Unnamed>`).
- (i3) **The whole UI runs through the .CONSOLE class-1 device ABI** — Open/Reset/Draw(write)/Read/Close via
  GS/OS device calls, with the dev/ref numbers stored once into every call block (occ-bump
  `gsos_device_call_thunk`); the driver is CLOSED on every exit (the 26-Jan-89 wrong-command-number fix).
- (i4) **The draw payload is a pre-built escape stream**, not per-char QuickDraw — it is a CONSUMER of the console
  driver's escape ABI (occ-bump `char_display_map`/`console_state_machine`).
- (i5) **It is invoked only if no saved name exists** — the prompt is conditional on the persisted name being null
  (ShowName branches out immediately if `UserName` length ≠ 0).

**LAYER-2 impl `{manager, spec-only}`** — `io/console_prompt_box.spec.md`.

**PROVENANCE:** Tim Harrington (TGH, 1988) + Mark S. Day (MSD, the SHR-timing + close fixes 1989), Apple 1988-89.

---

### 8. DEADCODE FINDING (no new prim) — `gsos.setupfiles/ATInit/ATInit.aii` is a vestigial DATA-ONLY stub

**improvement:** `deadcode` / `forward-stub`

**FINDING (no reusable primitive — recorded for the corpus's improvement layer).** `ATInit.aii`'s own header
(19-APR-88, GWS) states it: *"file is now only a stub to hold data, the only code here is an `rts` at the start to
prevent old load files from crashing if they attempt to execute this."* The 1.2 history shows it once moved all
the RAM-based AppleTalk protocols (PAP/RPM/ZIP) into the bank-$E0 language-card area and called their start
vectors; by 30-Apr-87 those moved to a dynamically-loaded `atload`, and by 1988 ATInit was reduced to:
- a single `rts` at the entry (the **backward-compat guard**: old load files that `jsl` here just return cleanly),
- a `loadrec` DATA record: a default **username** (empty, so ATResponder prompts), a **printer flag** `$A0`, a
  default printer **name/type/zone** (`'WBJ'`/`'LaserWriter'`/`'*'`), padded to fixed offsets (33/99/...).

**Why this matters (two tags):**
- `deadcode` — the executable half is a single defensive `rts`; the file is now a *data container* read by
  ATResponder (`Find_ATINIT` reads the username/printer-flag at EOF-133). The improvement note: this is a
  flat fixed-offset prefs blob that a modern owned responder would replace with a resource — but the **on-disk
  layout is a frozen contract** (ATResponder reads it by fixed offset: name length at +0, printer flag at +33).
- `forward-stub (Apple-HI fill-candidate)?` — NO. Evaluated case-by-case: this is a **GS-INTERNAL** AppleTalk
  config blob + a backward-compat execution guard, NOT an Apple-HI convention. Do NOT force it into the HI bucket.
  The `rts`-stub-to-protect-old-callers IS, however, a clean in-source instance of the **additive-never-subtractive
  / backward-compat-as-an-invariant** posture (an old caller must not crash) — credit it as a posture witness.

**FROZEN CONTRACT:** the ATINIT on-disk record layout (name@+0, printer-flag@+33, the */SYSTEM/SYSTEM.SETUP/
ATINIT path, the EOF-133 read offset) is an app-facing boot contract any compat substrate must keep
bit-faithful — frozen, not re-formatted.

---

## SELF-CHECK — completeness (the EXHAUSTIVE-bar table: every file/proc, technique captured?)

| file / proc | technique | captured as |
|---|---|---|
| ConsPatch `consPatch` | locate-by-DInfo + version-gate + footprint-verify + patch + stamp | **#1 version_gated_runtime_patch** (type specimen) |
| ConsPatch `skip_it`/`close_skip` | fail-silent (SysBeep) + close + restore-carry | #1 invariant i5 |
| QuickConsole `entry_patch` | inline/stack call-block locate + class decode + fast-path | **#2 scm_callpath_interpose** |
| QuickConsole `patch_os` | LC-bank-select + footprint-verify ×7 + install JSLs + NOP INCBusy | #1 (2nd witness) + occ-bump `altzp_lc_bank_trampoline` |
| QuickConsole signal NOP / `DECBusyEntry`/`ForceUnlockEntry` + LockFlag | direction-conditional self-NOP + restore + guard-flag-gated service skip | **#3 reentrant_signal_patch_window** |
| QuickConsole `main`/`resize_handle` | FindHandle(self)+SetHandleSize+GQuit 4,s flag | **#4 setup_file_resize_resident** |
| QuickConsole `get_console_entry`/`trap_handler`/`check_cons_version` | device-probe + Add/Reset-Trap DControl + self-locating trap install + multi-key version gate | occ-bump `gsos_device_call_thunk` + #1 invariant (multi-key gate); the trap-handler self-locate = occ-bump `return_addr_self_locate` |
| QuickConsole `find_fcr`/`deref` + fcr_fst_id char-FST==9 | file-ref→FCR→device-number resolve for the console fast-path | occ-bump (file-control-record deref; cross-ref the FST/FCR family) |
| QuickConsole `check_os_version` | _Version + proto-bit mask + ==$0303 gate | #1 invariant i2 (version gate) |
| ATResponder `MAIN`/`DeviceLoop` | DInfo-loop to find DeviceID $001D (.AFP entry) | occ-bump `device_probe` |
| ATResponder `realinstall`/reset splice | save softreset → jml ourreset → reinstall-on-reset | occ-bump `vector_intercept` + `reset_chain_reinstall` |
| ATResponder `ATPComplete`/`Ignore` | listen→match cmd==1→respond/release→re-queue | **#5 atp_responder_listener** |
| ATResponder `BuildPacket` | assemble info payload (ROM/OS/printer/FST version) into a BDS | #5 (the response build) |
| ATResponder `RegAgain`/`BumpName`/`ConcatName` | register + duplicate-bump + entity-name concat | **#6 nbp_name_dedup_bump** |
| ATResponder `ShowName`/`PrepareConsole`/`DrawBuff` | console modal prompt + SHR save/restore + terminator read | **#7 console_prompt_box** |
| ATResponder `Find_ATINIT`/`SaveName`/`SetTheMark` | read/write the ATINIT prefs blob (net vs local path, EOF-133 offset) | reads the #8 ATINIT contract; the path-resolve = occ-bump `pathname_parse` |
| ATInit (whole file) | rts-guard + default prefs DATA record | **#8 deadcode finding** (no prim) |

**Nothing reusable left uncaptured.** The remaining code is per-call composition (ORIGINAL, not a distilled
primitive): the specific call-block layouts, the specific escape stream, the specific version-format packing — all
instances of the captured primitives, marked ORIGINAL.

**Prims-per-file:** 4 source files → 7 NEW prims + 1 finding + ~9 occ-bumps. NOT under-walked (QuickConsole, the
big file, alone yielded #2/#3/#4 under the OS-internals lens — a software-only walk would have logged "it patches
the console driver" and missed the SCM-interpose / signal-window / resize-resident contracts).

**CROSS-PIECE flags:**
- #1 `version_gated_runtime_patch` is a likely **founding** entry for the `patch/` domain (sibling of
  `patch_vector_intercept` / `fpt_overlay` / `tail_forward` — but those INSTALL a handler; this VERIFIES + PATCHES
  a byte footprint). KEEP-SEPARATE unless a prior verify-before-patch entry exists.
- #5 `atp_responder_listener` — dedup vs the `atp_windowed_transaction` primitive (responder/server vs transaction/client;
  recommend KEEP-BOTH).
- #2/#3 are both **system-wide** blast-radius → pre-set `owned_status: delegated` (the blast-radius fence).

## PROVENANCE
SetupFiles - Branche/Turner/Harrington/Day/Seitz (Apple 1986-92). MODE-S owned-redrawn. occ. 1.
