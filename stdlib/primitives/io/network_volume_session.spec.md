# prim.io.network_volume_session — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.network_volume_session`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** A network filing layer (AppleShare FI) presents server volumes as local
ProDOS devices via two parallel-indexed tables: a SESSION TABLE (per logged-in server: SLS net/node, server
name, AFP version) and a NETWORK DEVICE TABLE (NDT, per mounted volume: owning session ref, volume ID,
local unit number, volume name). Login scans the session table for an already-open (net+node) match (returns
"already logged in"), else opens an ASP session and runs the login command; mount builds an AFP OpenVol packet,
finds a free NDT slot + a free local ProDOS unit, inserts the volume, registers it with ProDOS
(`PDOS_DEVICE`), and fires the Mount notification vector. Logout/unmount tears down the session and all its
NDT volumes. All tables are reset-cleared (via the reset chain) and login/logout symmetric.

**DATA MODEL.** SESSION_TBL[MAXSESSION] + parallel SESSION_NETH/NETL/NODE + SESSION_NAME[33-stride] +
SESSION_VERS. NDT (14 volumes): NDT_SESS/NDT_IDH/NDT_IDL/NDT_UNIT + NDT_NAME[NDT_NAMELEN-stride]. Per-call FI
parmlist via ZP0; AFP packet built in WS_COMBUF. AUN_RAM = the available-unit-number pool (ProDOS-8 active).

**INVARIANTS.**
- Session identity = SLS net + node; a duplicate login to the same (net,node) returns "already logged in"
  ($13), never a second session.
- The NDT and session tables are parallel-indexed (NDT_SESS links a volume to its session); logout unmounts
  every NDT entry whose NDT_SESS matches.
- Mount inserts a leading slash, validates name length (<NDT_NAMELEN=28), even-pads the AFP packet, optionally
  appends a password, and assigns a local unit from AUN_RAM (ProDOS-8) or the next free NDT slot.
- The volume ID returned by AFP OpenVol is stored in NDT_IDH/IDL and echoed to the caller; the Mount vector is
  fired only if installed.
- All state is reset-cleared (WSINIT/PFI_INIT) and re-cleared on the reset chain.

**EVIDENCE.** PFI `WSINIT`/`PFI_INIT` (zero SESSION_TBL/NDT/USER_NAME/SRCPATH/UMODE/VECTOR_*); `CFILOGIN`
(dup-server net+node scan → `_SAMERR` $13; ASP OpenSession→Command; session-name/net-name table fill);
`CFIMOUNT`/`FIMOUNT` (slash-insert, length check $05, AFP OpenVol bitmap `%00100000`, even-pad, password,
NDT insert, `PDOS_DEVICE`, Mount vector fire); `CFILOGOUT` (CLOSE_SESSION + VOL_UNMOUNT loop by NDT_SESS).

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
