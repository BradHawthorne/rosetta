# prim.io.cmd_char_escape_parser -- CANONICAL SPEC (the in-band escape-prefixed command-language parser with 1-/2-char Enable-Disable commands + a numeric argument accumulator)

**CANONICAL PRIMITIVE:** prim.io.cmd_char_escape_parser
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> Distillation of the GS/OS 6.0.1 Serial Firmware command processor (Command/InCmd). Owned-redrawn. How an output/input byte stream carries embedded configuration commands: a settable ESCAPE character introduces a command sequence; subsequent bytes are accumulated (a decimal number) and matched against a command table (single-char actions, two-char Enable/Disable pairs), with the parse state held in a per-port mode register so a command can span multiple bytes / multiple WRITE calls. The 'control panel from the data stream' pattern. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Every output byte passes through Command first. State lives in SERMODE {bit7 = in-command, bit3 = in-2-char-command, bits0-2 = which-command index, bit0 = chain-another}.

1. NOT in command: compare the byte to the current ESCHAR (the settable escape char; if ESCHAR=0, commands are disabled). No match -> return carry set (byte is data, pass through). Match -> save the cursor, set the command cursor ('?'), enter command mode (set SERMODE bit7), consume the byte.
2. IN command (SERMODE bit7 set): upshift the byte (and #$5F). If a digit ($30-$39): multiply the running NUMBER by 10 and add (number := number*10 + digit), set the 'seen a number' flag, stay in command mode. If a CONTROL char (<$20): make it the NEW escape char (a settable-escape command). Else look it up:
   - first the 2-char-command-first-letters table (cmd2list = 'LXFMEBCA'): a hit sets SERMODE bit3 (await the 2nd char) and records the index.
   - else the 1-char-command table (cmdlist = 'IKLN'+CR+'BDPQRSTZ'): a hit pushes the command's handler address (from a lo-byte cmdtable + a fixed hi page) and RTSes to it (the 'push addr, RTS-to-it' dispatch).
3. SECOND char of a 2-char command (SERMODE bit3 set): expect 'E' (enable) or 'D' (disable); set/clear the corresponding FLAGS/SERMODE bit per a MASK1/MASK2 table indexed by the command (FLAGS := (FLAGS and MASK1) or MASK2). Spaces between the two chars are ignored. 'LE'/'LD' alias to 'L'/'K'. An escape-char as the 2nd char means 'do the 1-char command and stay in command mode for the next' (the chain).
4. The command handlers (CmdB baud, CmdD data-format, CmdP parity, CmdN width, CmdS break, CmdT/CmdQ terminal-mode, CmdR reset, CmdZ zap, the I/K/L/N flag toggles) act using the accumulated NUMBER and then return via a common exit (cdone) that restores the cursor and updates the in-command bit per a carry (stay-in-command vs done).

The state persists across bytes AND across WRITE calls (it lives in SERMODE per port), so a command split across two writes completes.

## DATA MODEL

- SERMODE {bit7 in-cmd, bit6 terminal-mode, bit3 in-2-char, bits0-2 cmd index, bit0 chain}.
- ESCHAR (settable; 0 = commands off), NUMBER (the decimal accumulator), OLDCUR (saved cursor), the command cursor '?'.
- cmdlist[13] / cmd2list[8] (the command character tables), cmdtable[13] (handler lo-bytes), MASK1/MASK2[13] (the E/D AND/OR masks), TEMP (the cmd index scratch).
- SERMODE2 NFLAG (the 'seen a number' bit).

## INVARIANTS

- the escape character is SETTABLE and a 0 escape DISABLES commands entirely (ESCHAR=0 -> every byte is data) -- a security/transparency feature (an app that wants raw data sets ESCHAR=0).
- the parse state lives in SERMODE per port and PERSISTS across WRITE calls -- a command interrupted by a write boundary resumes (a real property: the state is in the driver, not the call).
- a numeric argument is accumulated decimal (number*10+digit) and the NFLAG records that a number was seen (so 'B' after a number is the baud-set, 'B' alone is the buffering-enable -- the same letter disambiguated by NFLAG).
- 2-char Enable/Disable commands fold one bit via FLAGS := (FLAGS and MASK1[cmd]) or MASK2[cmd] -- a uniform table-driven bit set/clear, the E or D selected by which mask pair.
- a control char in command position REDEFINES the escape char (the '^x' set-command-char) -- the parser can re-key itself.
- the cursor is swapped to a command cursor on entry and restored on exit (the visual feedback is part of the contract).
- the handler dispatch is the 'push handler-addr-1 then RTS' indexed jump (a call_dispatch instance -- cross-ref).

## EVIDENCE

Command: `bit sermode / bmi incmd` (in-cmd test); `eor eschar / asl / bne nocmd` (escape match, hi-bit ignored); the cursor swap (`lda cursor / sta oldcur / lda #cmdcur / sta cursor`). The digit accumulate: `ldy #10 / digloop adc number / dey / bne digloop`. The settable escape: `cmp #$20 / bcs ckdig / sta eschar`. The 2-char tables (cmd2list 'LXFMEBCA', cmdlist 'IKLN'+CR+'BDPQRSTZ'); CmdFound: `lda #>cmdcr / pha / lda cmdtable,x / pha / rts`. Enable/Disable: `lda flags,y / and mask1,x / ora mask2,x / sta flags,y`. The 'B after number = baud, B alone = buffering' NFLAG test in Cmd2Found.

## PROVENANCE

GS/OS 6.0.1 IIgs Serial Firmware (Command/InCmd) -- Michael Askins (MSA); Apple 1986. occ.1. The ^A command set descends from the Super Serial Card command language. No code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only first: a cmd_char_escape_parser<Cmds> driven by a settable escape char + a command table (1-char actions + 2-char E/D pairs) + a numeric accumulator, with state held across calls; the in-source ancestor of a terminal/modem command interpreter a comms surface reuses (sibling of console_state_machine).
