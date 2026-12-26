# prim.io.single_flight_cmdlist_mutex — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.single_flight_cmdlist_mutex`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** A logical call that may only have one outstanding instance (PAPStatus,
PAPOpen, ASP Command/Write/Close per session, ZIP GetZoneList/GetMyZone) uses its STORED USER COMMAND-LIST
POINTER as the busy flag: a zero pointer means free; on entry the handler tests `(ptr | ptr+2)` and returns an
"in use" error if non-zero, else stores the incoming cmdlist pointer (claiming the slot) and proceeds; the
completion routine zeroes the pointer (releasing it). No separate flag word is needed — the pointer is both
the busy indicator AND the saved continuation handle.

**DATA MODEL.** a 4-byte `xxcmdlist` (gzlcmdlist/statcmdlist/srec_cmdcmdlist/...) per logical call slot.
Zero = free. Stored on claim, cleared on completion.

**INVARIANTS.**
- The pointer doubles as flag + handle; `ora`-ing the two words tests busy in one shot.
- Claim (store) and release (zero) must bracket the whole async call; an early return must release.
- The release happens in the completion routine after the user cmdlist has been recovered from it.
- For per-session slots the same idiom appears in the session record (`srec_cmdcmdlist`/`srec_ccmdlist`).

**EVIDENCE.** ZIP `lda gzlcmdlist / ora gzlcmdlist+2 / beq callok` then `sta gzlcmdlist`; PAP `lda statcmdlist
/ ora statcmdlist+2`; ASP `cspcommand` (`srec_cmdcmdlist` test), completion `stz`-clears. The error codes
(`zipinuse`/`papinuse`/`sptoomany`) on a busy slot.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
