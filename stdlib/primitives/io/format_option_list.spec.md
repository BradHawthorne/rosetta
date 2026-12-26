# prim.io.format_option_list -- CANONICAL SPEC (structural / GS/OS device format-option list)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM / DATA MODEL (language-neutral)
The DATA model a formattable GS/OS block device returns from a get-format status call and consumes on set-format + format control calls: a self-describing list of FORMAT OPTIONS the media can be initialized to. Layout:

HEADER (4 words):
- number of entries in the list (0 = the device offers no format options).
- display count (how many entries a UI should show -- head-link count).
- recommended default option index (1-based).
- the option the currently-online media is formatted with (0 = unknown).

Then N ENTRIES, 20 bytes each:
- word: media-variables reference number (the option's 1-based id).
- word: link to the next reference number (a linked chain through the option list; 0 = end).
- word: FLAGS / format-environment bit-field (below).
- long: number of blocks the option formats the device to.
- word: block size (bytes/block, here 512).
- word: interleave factor (0 for a RAM device).
- long: a human-facing capacity number whose UNIT the flags select (e.g. 1024 with unit=K = '1024K').

FLAGS bit-field (low bits): bits 0-1 = FORMAT class {00 universal, 01 Apple, 02 non-Apple, 11 invalid}; bits 2-3 = SIZE unit of the trailing capacity long {00 bytes, 01 K, 02 M, 03 G}; higher bits reserved.

The RUNTIME state is two words: the CURRENT chosen option (set_format writes it after range-checking 1..n; format reads it to pick the block count, then resets to default), and the absolute available-block count (cached from the card so format can reset to the full size).

The option-count is DYNAMIC: it is computed at startup from the discovered card size -- a card with >800K (>=1600 blocks) offers BOTH the full-size and the 800K-downsize options (n=2); a smaller card offers none (n=0). So the same driver presents a different format_tbl depending on the silicon it found.

## INVARIANTS
- n==0 MEANS NO OPTIONS: get_format with n==0 returns a zero transfer count + no error (the device is not formattable to a choice); set_format/format then no-op or use the absolute size.
- THE OPTION INDEX IS 1-BASED AND RANGE-CHECKED: set_format rejects 0 and any index > n with a bad-parameter error (the `dec / cmp n / inc` range test); a valid index is stored as the current option.
- LIST LENGTH = n*20 + 8: get_format computes the byte length as (entries<<4)+8 and TRUNCATES the copy to min(list-length, request-count), reporting the real transfer count -- a caller may ask for less and get a prefix.
- FORMAT READS CURRENT, RESETS TO DEFAULT: format uses the current option's block count (or the absolute count if current==default/0), then always resets the current option to default -- a format is a one-shot, not a sticky mode.
- THE OPTION COUNT IS DISCOVERED, NOT STATIC: the header's entry-count + display-count are written at startup from the card size threshold (>=1600 blocks -> 2, else 0). The table's later entries pre-exist; only the visible count changes.

## EVIDENCE
format_tbl: `dc.w 2 (entries) / 2 (display) / 1 (recommended) / 0 (current)` then two 20-byte entries (refnum/link/flags=4 [universal,K]/blockcount/blocksize 512/interleave 0/capacity). formatOption + availableBlocks runtime words. startup: `cmp #1600 / lda #2 / bcs / dec/dec` then `sta format_tbl / sta format_tbl+2` (dynamic count). set_format: `lda format_tbl / beq inrange / lda [slist] / beq bad / dec / cmp format_tbl / inc / bcc inrange` then `sta formatOption`. get_format: `lda format_tbl (n) / asl x4 / adc #8 (length) / cmp req_cnt / bge ok / sta req_cnt` then copy-truncate. format: `lda formatOption / beq default / dec/asl x4/adc #8/tax / lda format_tbl+6,x (block count)` else `lda availableBlocks`, then `stz formatOption` (reset). The 23-Feb-93 SS change added the 800K (1600-block) second option.

## PROVENANCE
GS/OS 6.0.1 Slinky (RAM card) Driver slinky.aii v1.01 (format_tbl/get_format/set_format/format) -- MVS (the option list), SS (the 800K downsize options, 23-Feb-93). (c) Apple 1990-1993. occ. 1. Behavior understanding; no Apple code copied. The GS/OS formattable-block-device format-option DATA model.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a pure DATA model (the record layout + the flags bit-field + the runtime current/available words) + the three access verbs (get/set/format). Filled on demand when a formattable device surface is needed.
