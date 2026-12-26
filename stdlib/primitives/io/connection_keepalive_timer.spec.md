# prim.io.connection_keepalive_timer — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.connection_keepalive_timer`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** A connection-oriented protocol keeps the link alive and detects death with
quarter-second timers installed via the AppleTalk timer-queue (install command $480, remove $500). On open it
installs a connection timer preset to a timeout count (ASP `conntime`=2 min, PAP `maxconn`); every activity
calls `resettime` to RELOAD the count, so the timer only fires after a true idle interval, at which point its
completion closes the connection and fires the user attention routine. Tickle requests (periodic no-op ATP
sends) keep the PEER's timer alive symmetrically. RPM uses a DUAL-timer variant: a short flush timer (push a
partial output buffer) plus the long inactivity timer.

**DATA MODEL.** timer block = `{$80,$04(timer cmd),result, iocomp, ...count...}` installed via RamDispatch;
`insqtr_count` = reload count; `instimer`($480)/`rmvtimer`($500). `resettime` rewrites `insqtr_count` to the
full timeout on activity. RPM `flushtimer` (ftime) + `rpmconntimer` (ctime).

**INVARIANTS.**
- The timer is RELOADED (not restarted) on every activity (`resettime`) — only true idle fires it.
- Expiry closes the connection AND fires the user attention/close completion (single owner of teardown).
- Tickles keep the peer alive; the local timer keeps US detecting peer death — symmetric.
- Install ($480) / remove ($500) are balanced; a forgotten remove leaks a timer-queue entry.
- RPM's dual timer: flush is short + reloaded per char (`bufferchar` resets it); conn is long.

**EVIDENCE.** ASP `resettime` (`lda #conntime / sta insqtr_count`), `timercomp`→`closeconnection`;
`instimer equ $480 / rmvtimer equ $500`. PAP `conntimer`/`opentimer`; RPM `installflush`/`installconn`/
`flushcomp`/`conncomp` dual timers.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
