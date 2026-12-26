# prim.io.mnemonic_command_string_table -- CANONICAL SPEC (ASCII mnemonic command templates over a character device)

**CANONICAL PRIMITIVE:** `prim.io.mnemonic_command_string_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of the Pioneer 4200 / 2000 laserdisc drivers. Owned-redrawn.
> A media command is realized as a SHORT ASCII MNEMONIC string (e.g. 'SE' search, 'NF' scan-forward, '?T' query-time), terminated by a CR, written to a GS/OS character (serial) device. Parameterized commands carry the argument as ASCII digits spliced into a FIXED template byte. The device answers with a reply line.

## ALGORITHM (language-neutral, owned-redrawn)
- Static command vocabulary: each command is a counted ASCII string (`str 'SE'`, `str 'NF'`, `str '?F'`, ...). A CR is appended at issue time (a shared `CR dc.b 2,13,10` constant) to terminate the device command.
- A command WITH an argument uses a template with a placeholder byte: `BaudStr1 dc.b 3, 9('ctrl-i'), 0, 'B', 13` -- the driver overwrites the `0` byte with the ASCII argument digit before sending (e.g. baud index, data/stop-bit code), then sends the patched template.
- To issue: PushLong the command-string pointer + the device, call the write-then-await-reply path (request_reply_error_char); a query command ('?F'/'?T'/'?C') sends the mnemonic and reads back a position/status reply.
- Some commands prepend a control character (ctrl-i = $09) that the player firmware treats as a config-mode escape (baud/data/stop/parity setup).

## DATA MODEL
- command table: a set of counted ASCII strings, one per media command.
- templated command: {length, [ctrl-prefix], placeholder-byte(s), command-letter, CR} -- argument spliced into the placeholder.
- a shared CR/terminator constant.

## INVARIANTS
- Every command is CR-terminated on the wire (the player parses line-at-a-time).
- An argument command splices the ASCII digit into a fixed offset of a re-used template (mutate-in-place then send) -> single-flight per port.
- The mnemonic order/spelling is the player's published command language (Pioneer LD-V4200/2000); the driver owns only the host-side table.
- Query commands ('?X') expect a reply line; action commands may or may not (governed by request_reply_error_char's NeedWait).

## EVIDENCE
P4200.aii command strings at ~2108-2157 (InitCmd..ScanRevCmd) + the spliced BaudStr0/1/DataStopStr at ~2104-2106 (the `0` placeholder overwritten by `sta DefaultCmd2+1` etc.) + the query strings GetFrameStr/GetTimeStr/GetChapStr at ~3055. The CR constant `dc.b 2,13,10`.

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl P4200.aii + P2000.aii -- Dan Hitchens (DDH), Aug 1989-1990. (C) Apple 1989,1990. occ. 2 (P4200 + P2000).

---
