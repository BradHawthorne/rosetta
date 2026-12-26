# prim.hi.mdef_dispatch — CANONICAL SPEC (the menu defproc: standard/custom MenuProc dispatch + draw-title fallback)

**CANONICAL PRIMITIVE:** `prim.hi.mdef_dispatch`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Menu Manager (Tool $0F) menumgr.asm. Owned-redrawn.
> The MENU specialization (MDEF) of the `prim.hi.defproc_dispatch` family (cross-leg MERGE: the menu message
> set + the standard/custom fork are the parameterization).

## ALGORITHM (language-neutral)

The Menu Manager never hard-codes how a menu draws or hit-tests. A single dispatch routine takes a MESSAGE in one register and a parameter in another, plus the current menu's rect/cursor/handle on direct page. It reads a MenuProc field (a long pointer) from the menu record: if non-zero the menu is CUSTOM and dispatch forwards the message to the application-supplied defproc (a pascal-ABI long call passing handle, message, rect-ptr, x, y, param, with space for a result); if zero the menu is STANDARD and dispatch indexes a small built-in jump table by (message*2) to the manager's own draw/choose/size/title/item/getID handlers. A custom defproc may decline a draw-title message (return 0) and the manager falls back to its own default title draw — the one cooperative override path. A mChoose to a custom-but-disabled menu short-circuits to 'no hit' unless help mode is on or ALWAYSCALLMCHOOSE is set.

## DATA MODEL

Messages: mDrawMenu=0, mChoose=1, mSize=2, mDrawTitle=3, mDrawItem=4, mGetItemID=5. Inputs: message (X), param (A), menurect (RECT), x/y cursor, menuhand+menuptr. Output: a returned value in A (hit/part code | width/height | flag). The standard table is 6 word-offsets; the custom path passes a 7-slot pascal frame.

## INVARIANTS

- The MenuProc field selects standard-vs-custom with a single non-zero test — the custom hook is data on the record (the skinnable seam).
- draw-title is the only message a custom defproc may decline (return 0 => manager draws default title).
- mChoose to a custom DISABLED menu returns no-hit UNLESS help mode (G_HELP) or ALWAYSCALLMCHOOSE.
- After a custom (long_call) defproc returns, the manager re-locks the menu bar and re-dereferences menuhand (the defproc may have moved memory).

## EVIDENCE

menumgr.asm dispatch PROC: the MenuProc+1 non-zero test forking standard/custom; the standards word-table of 6 handlers indexed by message*2; the pascal frame pushed before long_call; the cpx #mDrawTitle / brl draw_title fallback; the re-deref of menuhand after the call. Message equates in MenuEquates.asm (mDrawMenu..mGetItemID = 0..5).

## PROVENANCE

GS/OS 6.0.1 Menu Manager (Tool $0F) — Dan Oliver (MDEF model), Harry Yee (MAX port). occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only; merges into the defproc family entry. A skin feeds a draw-only defproc — look-only by construction.

---
