# prim.hi.boot_modifier_install_gate — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.boot_modifier_install_gate`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Easy Access). No Apple code copied.

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Gate whether an init/INIT-style extension installs itself by reading a
HELD modifier key at boot/init time: if the user is holding a designated modifier (here the Option key) when
the extension's init runs, SKIP installation (the conventional "hold a key to disable this extension at
startup" affordance). Read the live hardware modifier register, test the designated bit, and branch to a
clean no-install exit if held. This is an Apple-HI startup convention (hold-a-key-to-bypass) shared across
the platform (the Mac "hold Shift to disable extensions" is the same convention's Mac expression).

**DATA MODEL.** The hardware modifier register (`KEYMODREG $E1C025`) + the designated bit (`kmOption`).
A clean-exit path that does no install.

**INVARIANTS.**
- READ THE LIVE HARDWARE register at init (not a cached toolbox state) — the user is holding the key right
  now, before the event system is even running.
- THE BYPASS IS CLEAN: a held key skips ALL install side-effects (no half-installed patches) and returns
  normally (the system continues booting without the extension).
- The designated key is a fixed convention the user must know (documented affordance).

**EVIDENCE.** `Install`: `jsr GetKeyModBits; and #kmOption; beq ok; brl exit (don't install patch)`. The
`exit` path does `plb; rtl` with nothing installed.

**PROVENANCE.** GS/OS 6.0.1 Easy Access `EasyAccess.aii` `Install` (option-key gate) — Don J. Brady, Apple
1989-1990. occ. 1.  improvement: `none`.

forward-stub note: the "hold-a-modifier-at-startup-to-bypass-an-extension" affordance is an **Apple HI
startup convention** (Apple's unified HI guidelines, realized as Mac "hold Shift = no extensions", GS
"hold a key = skip the INIT") — author Don J. Brady, 1989. NOT Mac-specific intent; an Apple-HI-general
convention any extension-loader should complete uniformly.

## PROVENANCE
EasyAccess - Brady/JLM-Mensch/DAL (Apple 1989-91). Owned-redrawn. occ. 1.
