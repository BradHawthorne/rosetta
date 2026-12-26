# prim.io.delimited_read_transfer — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.delimited_read_transfer`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
The GS/OS READ call supports a NEWLINE mode: transfer stops at the first occurrence of any character in a caller-set newline list (each character optionally masked, so e.g. the high bit is ignored in the match). DOS 3.3's read_newline implements it as a copy loop that scans as it copies. Setup: deref the FST's newline list (fcr_newline -> nl_list_ptr), load the mask (fcr_mask -> nl_msk) and the list length (nl_len). FAST PATH (nl_len==1): pull the single newline byte; per source byte, copy src->dst, AND the copied byte with nl_msk, compare to the newline char, branch out on match; for a TEXT file (dos_type==0) strip the high bit ($7F) before the compare so DOS's high-bit-set text bytes still terminate correctly. SLOW PATH (nl_len>1): per byte, after the masked load, scan the newline list (an inner loop over nl_len entries comparing the masked byte to each list char) and terminate on any hit. Both paths increment recent_xfer per byte moved and exit with carry SET if a newline was found, carry CLEAR if byte_cnt was exhausted first. The mode toggling (8-bit for the byte loop, 16-bit to read the per-byte dos_type from the fcr) is bracketed with sep/rep per iteration in the source.

## DATA MODEL
inputs: src_scratch (src ptr), user_ptr (dst ptr), byte_cnt (max bytes), nl_list_ptr (newline char list), nl_msk (per-char AND mask), nl_len (list length), text_flag (TEXT high-bit handling), dos_type (0 = text -> strip high bit on compare). outputs: recent_xfer (bytes moved), carry (newline hit?). The newline list + mask live in the FCR (fcr_newline/fcr_mask/fcr_newline_len).

## INVARIANTS
- the terminator is included in the transfer (the byte that matches IS copied, then the loop stops) — newline-read returns up-to-AND-INCLUDING the newline.
- the match is on the MASKED byte (byte & nl_msk == nl_char) so a mask of $7F makes the match high-bit-insensitive (DOS text bytes carry the high bit).
- TEXT files (dos_type==0) strip the high bit on the compared copy; non-text files transfer bytes verbatim (the high bit is data).
- carry on exit DISTINGUISHES 'stopped at newline' (set) from 'ran out of requested bytes' (clear) — the caller needs both outcomes.
- recent_xfer is the authoritative count of bytes actually moved (it drives the transfer_count the READ call returns), separate from byte_cnt (the request).

## EVIDENCE
read_newline PROC: fast_nl (single-char masked compare + text high-bit strip) and slow_nl (the @cmp_loop inner scan over nl_len list entries), the per-byte dos_type re-read with sep/rep bracketing, inc recent_xfer, the carry-set @hit_nl vs carry-clear fall-through. The READ call's find_offset/fetch_fcr setup that primes nl_msk/nl_len/eof/mark and selects newline vs plain transfer.

## PROVENANCE
GS/OS 6.0.1 DOS 3.3 FST read_newline + read setup — Monte Benaresh. (c)Apple 1988-1992. occ.1. MODE-S, owned-redrawn.

## SIGNATURE
copy bytes src->dst up to byte_cnt, STOPPING after the first byte that (after AND-masking with nl_msk) matches any byte in the newline list; two paths: fast_nl (single newline char, masked-compare per byte) and slow_nl (multi-char newline list, inner compare loop over nl_len entries); for a TEXT file (dos_type==0) the high bit is stripped on the COMPARE copy (and optionally the stored data per text_flag) so a high-bit-set DOS text terminator still matches; recent_xfer counts bytes actually moved; carry-set on exit = a newline was hit (vs byte_cnt exhausted).
