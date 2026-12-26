# prim.hi.exclusive_latch_group — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.exclusive_latch_group`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Maintain a mutually-exclusive selection across N LATCHING controls (icon buttons / sticky CDEFs) that have NO Control-Manager radio family. A model variable holds the current selection index. On a HIT to control i: (1) IDEMPOTENCE GUARD — if model==i, return (the latch is already shown; re-clicking the selected one is a no-op, never a deselect); (2) PEER-RELEASE — for the previously-selected control j!=i, SetCtlValue(j,0) then DrawOneCtl(j) so its latch visibly releases; (3) COMMIT — set model:=i (the hit control's own latched value was already set to 1 by the host's TrackControl on the sticky CDEF, so the owner does NOT re-set it — it only releases the loser); (4) PERSIST — write the (model-derived) enum to the backing store. On panel BUILD/INIT: read the persisted enum, set the matching control's value=1 (SetCtlValue), set the model — establishing the initial exclusive state to match the store.

## DATA MODEL
N latching controls with stable handles (icon-button control handles); a model index var (current_media: 0=LocalTalk,1=Ethernet); a persisted enum in the settings store (BRAM $61: 1=Local,2=Ether) related to the model by a fixed affine map (store = model+1).

## INVARIANTS
- 1. IDEMPOTENT ON THE SELECTED MEMBER: a hit on the already-selected control is a NO-OP, never a deselect — the group always has exactly one member latched (one-of-N, never zero-of-N). This is what distinguishes an exclusive GROUP from N independent sticky toggles.
- 2. OWNER RELEASES THE LOSER, HOST LATCHES THE WINNER: the hit control's value=1 is already set by the sticky CDEF's TrackControl (sticky_toggle_track) before the HitCDEV message arrives; the owner's job is ONLY to clear the PARTNER (SetCtlValue 0 + DrawOneCtl). Re-latching the winner would be redundant; clearing the loser is mandatory (else two stay pressed).
- 3. EXPLICIT REDRAW PER PEER: SetCtlValue alone does not repaint a latching icon — DrawOneCtl(peer) is required so the released latch is visible immediately (a latching icon draws hilited iff value!=0, per sticky_toggle_track).
- 4. MODEL IS THE TRUTH, STORE IS THE PERSISTENCE: the model var mirrors the latch state in memory; the store is written on every commit so the panel is stateless across opens (re-derive the exclusive state from the store at INIT).
- 5. INIT MIRRORS THE STORE: at panel build, read the persisted enum, SetCtlValue=1 on the matching control + set the model — the initial paint must agree with the persisted truth (no control defaults to pressed independently of the store).

## EVIDENCE
network.aii hhm (HitCDEV) @set_local/@set_ether: `lda current_media / beq hhm1` (idempotence guard — already that media, do nothing), `stz current_media` (or `inc a/sta`), then load the PARTNER handle (etherIcHdl when selecting local, localIcHdl when selecting ether) → `@clear_icon: phy/phx (handle for DrawOneCtl) / pea $0000 (new value) / phy/phx / _SetCtlValue / _DrawOneCtl`, then `lda current_media / inc a (affine→BRAM) / ldx #$0061 / jsr wbp`. icc (InitCDEV) mirrors: `ldx #$0061 / jsr rbp / cmp #$0002 → @ether else @local`, `stz/inc a sta current_media`, `pea $0001 / phx/pha / _SetCtlValue` on the matching icon. The standard radioProc P8/GS pair (P8_id/GS_id, radioProc procRef) is the Control-Mgr-auto-exclusive COUNTEREXAMPLE — it needs NO peer-clear (hhm just SetCtlValue+writes BRAM $62), which is exactly why the icon group needs this primitive and the radio group does not.

## PROVENANCE
Network CDEV - Stein/Benaresh/DAL (Apple 1990-93). MODE-S owned-redrawn. occ. 1.
