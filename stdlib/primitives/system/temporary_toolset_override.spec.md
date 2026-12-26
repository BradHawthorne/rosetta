# prim.system.temporary_toolset_override -- CANONICAL SPEC (a symmetric save -> install-private-FPT+vectors -> fully-restore override of live toolsets)

**CANONICAL PRIMITIVE:** prim.system.temporary_toolset_override
**TAGS:** {level: structural, form: spec-only}  DOMAIN: system/

> Source-input distillation of the GS/OS 6.0.1 MIDI Tool Set input bracket (midi.control.aii begininput/endinput; the MIDI-polled Event-Mgr + cursor patch, Mark Cecys 3-20-89). Owned-redrawn. The pattern by which a toolset TEMPORARILY redirects a few entries of OTHER live toolsets (+ ROM jump vectors) and restores every one on exit. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

To make a few Event-Manager + QuickDraw calls poll MIDI input while active (so MIDI data is not lost during a GetNextEvent spin), begininput:
1. SAVE the live FPTs: _GetTSPtr(EventMgr) -> Real_EM_FTP; _GetTSPtr(QuickDraw) -> Real_QD_FTP (the current dispatch-table pointers, ROM or already-patched).
2. INSTALL private FPTs: _SetTSPtr(EventMgr, EMCallTable); _SetTSPtr(QuickDraw, QDCallTable). EMCallTable is a PARTIAL table: most entries are 0 (inherit the real one), only ~6 (GetNextEvent/EventAvail/GetMouse/Button/StillDown/WaitMouseUp + PostEvent/FlushEvents/GetOSEvent/OSEventAvail) point at MIDI-polled versions. QDCallTable overrides only SetCursor + UserInitCursor (using DCB.L fillers to skip the unchanged entries).
3. SWAP ROM jump vectors: save $E01FCC/CE (DrawCursor) + $E01FD0/D2 (UndrawCursor) -> D_Cursor_Save/UD_Cursor_Save, install JDC/JUDC (jml iDrawCursor/iUndrawCursor); save+swap the $0D mouse vector via _GetVector/_SetVector.
endinput REVERSES every step in mirror order: _SetTSPtr(EM, Real_EM_FTP); restore the $0D mouse vector; _SetTSPtr(QD, Real_QD_FTP); restore the $E01FCC-D2 cursor vectors.

## DATA MODEL

- Real_EM_FTP / Real_QD_FTP (longs): the SAVED original dispatch-table pointers (the restore keys).
- D_Cursor_Save / UD_Cursor_Save / MouseAdrs (longs): the saved jump vectors.
- EMCallTable / QDCallTable: the PRIVATE partial FPTs (count word + per-entry addr-1, 0 = inherit).

## INVARIANTS

- the override is SYMMETRIC + FULLY REVERTED: every save in begininput has its exact restore in endinput; nothing leaks past a begin/end pair (revert hygiene).
- the private FPT is PARTIAL (additive overlay): unlisted entries are 0 and INHERIT the real toolset (a SetTSPtr-merge), so only the named calls change -- never subtractive, never a full replacement.
- the saved key is the LIVE pointer (not a hardcoded ROM address): the restore puts back whatever was there (ROM or a prior patch), composing safely with other patches.
- the redirected EM/QD calls add MIDI-polling but otherwise behave identically (look-only at the toolset-contract level).
- the bracket is balanced against re-entry: begin sets enable flags, end clears them; an un-begun end is a no-op.

## EVIDENCE

begininput: _GetTSPtr/_SetTSPtr for EM(6) and QD(4) with EMCallTable/QDCallTable; the $E01FCC-D2 save+swap; the $0D mouse _GetVector/_SetVector. endinput: the exact mirror restore. EMCallTable is the partial table (mostly DC.L 0). QDCallTable uses DCB.L $8D,0 / DC.L SetCursor-1 / DCB.L $3B,0 / DC.L UserInitCursor-1 / DCB.L 24,0 to override exactly two entries. Mark Cecys' 3-20-89 header notes this IS the MIDI-polling patch of QD cursor + EM. Cecys' 5-25-89 discardoutbuf fix (EmptyOutBuf returning A=1 misread as an error) is an adjacent revert-discipline bug.

## PROVENANCE

GS/OS 6.0.1 MIDI Tool Set midi.control.aii -- Don Marsh (DM 1987), Mark Cecys (MC, the 3-20-89 MIDI-polled EM+cursor patch). Owned-redrawn; no Apple code copied. Cross-ref prim.system.dispatch_table_install + prim.patch.vector_intercept (the install mechanisms it composes).

## IMPL (LAYER 2) -- ON DEMAND

c: a toolset_override_bracket(toolset, partial_fpt, vector_list) RAII-style object: save the live FPT + named vectors, install a partial (merge) FPT + the vectors, restore all on scope exit. The canonical reverted override pattern.
