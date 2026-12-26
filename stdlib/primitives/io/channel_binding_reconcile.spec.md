# prim.io.channel_binding_reconcile -- CANONICAL SPEC (persisted channel->driver/port binding with diff-on-change selective reload)

**CANONICAL PRIMITIVE:** `prim.io.channel_binding_reconcile`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of the Media Control CDEV. Owned-redrawn.
> A control panel binds N abstract CHANNELS each to a (driver, port) pair, persists the bindings in a config file, and on apply RECONCILES: for each channel, compare the new driver+port name to the previously-loaded one and UNLOAD only the channels whose binding CHANGED (leave unchanged channels running). On a networked (AppleShare) boot the config file lives under the per-user path.

## ALGORITHM (language-neutral, owned-redrawn)
1. ENUMERATE drivers: scan a well-known directory (*:System:Drivers:Media.Control:) for loadable files whose aux-type is the media-control band ($04xx); build the selectable driver list. Likewise enumerate ports (serial Modem/Printer + a SCSI pseudo-port if any SCSI device is present + a game/none port).
2. PERSIST: read/write the Media.Setup config file (a per-channel record of {driverName, portName}); on a networked boot resolve the path via AppleShare GetUserPath (_FSTSpecific FST=$000D cmd=8) so each user has private bindings; a locked Media.Setup raises an alert rather than silently failing.
3. RECONCILE on apply (the toolset must be loaded+started first -- LoadOneTool 38, MCStartUp): for channel 8..1, fetch the old driver name + old port name (from the prior load) and the new ones; byte-compare both (length then chars). If EITHER changed, _MCUnloadDriver(channel) (shutdown+unload that channel's driver) so the next use reloads the new binding; if unchanged, leave it.
4. lifecycle hygiene: if THIS apply loaded/started the toolset, shut it down + unload it after reconciling (don't leak the tool).

## DATA MODEL
- per-channel binding: {driverName:pstr, portName:pstr} x N(=8) channels, in Media.Setup.
- the prior-load shadow: OldDriversName[]/OldPortsName[] vs the new C2Device[]/CPort[].
- the driver list (aux $04xx enumeration) + the port list.
- toolset call vectors: MCStatus $0626, MCStartUp $0226, MCShutdown $0326, MCUnloadDriver $0B26 (tool 38=$26).

## INVARIANTS
- reload is SELECTIVE: only channels whose driver OR port name changed are unloaded (compare length then bytes; a length-0-vs-0 also triggers unload) -- minimizes disruption.
- the toolset must be loaded+started before reconciling; if this apply loaded it, it is unloaded after (no leak).
- on AppleShare, the config path is the per-user path (private bindings); a locked config raises a user alert.
- only aux $04xx files appear as candidate drivers (the media-control band gate).
- a media channel needs BOTH a driver AND a port selected (the CDEV alerts on a half-selection).

## EVIDENCE
MediaCtrl.aii: the UnloadLoop diff at ~1190-1250 (OldDriversName/C2Device + OldPortsName/CPort compare, _MCUnloadDriver $0b26 on change), the toolset load/start at ~1167-1185 ($0626/$0226), the AppleShare GetUserPath at ~993-1044 (FST $000d cmd 8, '*:System:Drivers:Media.Control:'), the $04xx aux gate (history 3/20/90), the locked-Media.Setup alert.

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl MediaCtrl.aii -- Dan Hitchens (DDH), with code from Tim Harrington + Scott Kuechle (the DirectConnect-CDEV lineage). (C) Apple 1988-1991. occ. 1.

---
