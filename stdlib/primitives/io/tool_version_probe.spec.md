# prim.io.tool_version_probe - CANONICAL SPEC (GS/OS-leg)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM
To enumerate the installed toolsets and their versions WITHOUT a directory of tools, walk tool NUMBERS and use the dispatcher's own error boundary as the terminator. Two complementary scans:
  VERSION SCAN (GetVersions): for tool number N descending, make the Version call (`call# = $N04`, i.e. tool N call 4) via $E10000. If it returns error (tool absent), optionally LoadOneTool(N) and retry, Unload after; store the returned version word in versionTable[N]. Stop at N==0/boundary. To find the TOP of the range, scan UP making the Version call until you hit the 'invalid version call' error ($0001) - that N is one past the last installed tool.
  SHUTDOWN SCAN (turnOffTools): symmetrically, from the discovered top down to tool 2, make a Status call (`$N02`) to see if the tool is active; if active, make a Shutdown call (`$N03`) - but SKIP the Resource Manager (tool $1E) so the resource search path survives the teardown.

## DATA MODEL
- the call number is `(toolNumber << 8) | functionNumber`; function 4 = Version, 2 = Status, 3 = Shutdown, all via the $E10000 trap.
- versionTable[toolNumber] = packed version word (see int2dec_version_format), $FFFF = absent/failed.
- the dispatcher errors: 'invalid version call' ($0001) marks the upper tool-number boundary; a per-tool error marks that tool absent.

## INVARIANTS
1. The dispatcher's error code IS the terminator - no separate count of installed tools is kept (self-describing range).
2. NEVER shut down the Resource Manager ($1E) during a mass shutdown (its search path is needed by everything after) - turnOffTools explicitly `cmp #$001E; beq skip`.
3. Status before Shutdown: only shut down a tool the Status call reports active (the 14-Mar-91 GAB fix - shutting an inactive tool errored).
4. A tool absent at Version-scan time may be LOADable from disk (LoadOneTool) just to read its version, then must be UnloadOneTool'd (don't leave a probe-loaded tool resident).
5. The version word is read EXACTLY as returned (no normalization at probe time; formatting is a separate step).

## EVIDENCE
- Launcher.aii turnOffTools: `PushWord #$0402` then `Loop1: ... jsl $E10000; cmp #$0001; bne Loop1` (find top via invalid-version error); `Loop2: ... adc #$0200 (Status); ... sbc #$0300 (Shutdown); cmp #$001E; beq Loop2 (skip RM)`.
- Dialog.aii GetVersions: `Loop: tax; jsl $E10000; bcc VerOK; ... _LoadOneTool; ... jsl $E10000; ... _UnloadOneTool` then `_GetVersionGS` for the OS (tool 0).

## PROVENANCE
- Source: GS/OS 6.0.1 - `GSToolbox/Sys.Resources/Launcher.aii` (turnOffTools), `Dialog.aii` (GetVersions).
- Authors: Steven Glass (original), Harry Yee, Greg Branche (GAB).
- Leg / piece: GS/OS leg . tb.sysresources . occ.2
- Owned-redrawn: re-authored; no Apple code copied.
