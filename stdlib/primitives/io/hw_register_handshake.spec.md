# prim.io.hw_register_handshake — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.hw_register_handshake`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A synchronous handshake over a memory-mapped command/data/status register triple (here the ADB key-micro: CMDREG/DATAREG/KMSTATUS). SEND (CMDSEND for commands, SENDDATA for data — same code, differing only in the carry that selects the stack-cleanup count): SEI; retry-loop (Y=10): read KMSTATUS, rotate the command-register-full bit into carry; if full, decrement the retry counter and loop; if free, write the byte to CMDREG, then spin a bounded timeout (X=7500 ~ 30ms) waiting for the key-micro to consume it (full bit clears); on timeout -> TIMEOUTERR (carry-set error, beep, SYSDEATH path). RECEIVE (RCVDATA): SEI; bounded spin (X=11500 ~ 50ms) on KMSTATUS data-full bit; read DATAREG. The clock-chip extended-RAM path (XTNDBRAM/ACCCLOCK) is the SAME idiom over CLOCKCTL. Interrupt state (PHP/SEI/PLP) brackets every transfer so a partial handshake can't be interrupted.

## DATA MODEL
the register triple {CMDREG, DATAREG, KMSTATUS} with status bits {cmd-reg-full=LSB, data-full=$20}; bounded counters (retry Y=10, timeout X=7500/11500); the carry as the send-vs-data discriminator for stack cleanup.

## INVARIANTS
- every transfer is SEI-bracketed (PHP/SEI ... PLP) — a half-sent command corrupts the micro; interrupts must not interleave
- the status bit MUST be polled before EACH write (command-register-full) and before EACH read (data-full) — writing a full register or reading an empty one desyncs the protocol
- every spin is BOUNDED (DEX timeout) — a dead micro yields a clean carry-set error, never a hang (the ~30ms/~50ms windows are calibrated to the key-micro, and the comment warns the KEYUC delay must match)
- the send path retries up to 10x on a busy command register before giving up (transient busy is tolerated; persistent busy is an error)
- on error the stack-cleanup count differs for the command vs data caller (carry carried from CMDSEND/SENDDATA selects CLEAN4 vs the extra PLX) — the handshake owns its callers' frame discipline

## EVIDENCE
CMDSEND/SENDDATA/COMMSEND/RCVDATA/TRYMORE/TIMEOUTERR read in full in KEYMICRO.CP.RESET.aii; XTNDBRAM/ACCCLOCK in BRAM.INTR071.aii; the status-poll, bounded timeout, retry, SEI-bracket, and carry-selected cleanup are explicit.

## PROVENANCE
IIgs ADB key-micro reset/control-panel handshake (Peter & Fern 1985-87, Joe Bo 1987-89) + the DS-clock extended-RAM access (Fern Bachman, Joe Bo). (C) Apple 1985-1989. (occ.2: key-micro + clock chip)
