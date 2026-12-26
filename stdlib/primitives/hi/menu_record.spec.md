# prim.hi.menu_record — CANONICAL SPEC (the MenuBar/Menu/Item record model + tri-state name refs)

**CANONICAL PRIMITIVE:** `prim.hi.menu_record`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Menu Manager record model. Owned-redrawn.
> Parallels `prim.hi.control_record` — the MenuBar record IS a control-record prefix.

## ALGORITHM / DATA MODEL (language-neutral)

The menu data model is three nested records. (1) MENUBAR is a control record (CtlNext..CtlColor) followed by MenuList: a zero-terminated array of menu handles. (2) MENU record: MenuID, width, height, MenuProc (the custom-defproc long pointer = the skin hook), a 1-byte MenuFlag + 1-byte MenuRes, NumOfItems, TitleWidth, TitleName (ptr/handle/resID per the flag's top two bits), MenuCache handle, then ItemList. (3) ITEM record: ItemID (0=last), ItemChar, ItemAltChar, ItemCheck, a 2-byte ItemFlag, ItemName ref. Names everywhere are POLYMORPHIC references: the top two bits of the relevant flag word select pointer / handle / resource-ID — the same tri-state encoding for titles, item names, and item icons.

MenuFlag bits: M_ENABLED $80, M_NO_XOR $20, M_STANDARD $10 (1=custom), M_CACHE $08, M_INVIS $04, M_SCROLL $02, M_POPUP $01; M_RESOURCEID $8000/M_HANDLE $4000 (title ref kind) + ALWAYSCALLMCHOOSE $0100. ItemFlag: I_ENABLED, I_NO_XOR, style bits, I_NEWSTRUCTURE $0400 (extended struct w/ icon), reference-kind top bits.

## INVARIANTS

- MenuProc non-zero <=> custom menu (also the M_STANDARD bit) — the single field that flips the MDEF fork.
- Tri-state name references: the top two bits of a flag word uniformly encode {pointer, handle, resourceID} for titles, item names, and icons — one decode rule, three sites.
- Zero-terminated lists: MenuList ends on a zero handle; ItemList ends on ItemID 0 — the terminator is authoritative for custom menus.
- MenuBar IS a control record: its first BARSIZE bytes are byte-identical to a control-record header (the popup bridge relies on this).

## EVIDENCE

MenuEquates.asm: the MENUBAR/MENU/ITEM/ITEM2/CACHE record equates, the MenuFlag + ItemFlag bit equates, the M_RESOURCEID/M_HANDLE tri-state encoding, I_NEWSTRUCTURE, the rMenuBar/rMenu/rMenuItem resource layouts. menumgr.asm corroborates the decode.

## PROVENANCE

GS/OS 6.0.1 Menu Manager record model — Dan Oliver; Steven Glass (02-Oct-88 two-byte item flag); Harry Yee (20-Dec-89 item-icon extended structure). occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only; a pascal record interface on demand. Note the deliberate control-record-prefix overlap with `prim.hi.control_record`.

---
