# prim.io.deferred_response_completion — CANONICAL SPEC (preempt an in-flight async command, defer + replay its response to the registered completion vector)

**CANONICAL PRIMITIVE:** `prim.io.deferred_response_completion`
**TAGS:** `{level: structural, form: spec-only}`  DOMAIN: `io/`

> MODE-S owned-redrawn distillation of GS/OS 6.0.1 ADB tool set pending/response handling. No Apple code copied. The sequencing contract that lets a SYNCHRONOUS immediate command run while an ASYNCHRONOUS pending command is in flight, without losing the pending command's response.

## ALGORITHM (language-neutral)
A pending (async) command was issued and will be answered later by an interrupt. Before that answer arrives, the caller issues an IMMEDIATE (synchronous) command. The wire can carry only one transaction at a time, so the immediate command must PREEMPT — but the pending command's response must NOT be dropped. The mechanism is a two-flag defer-and-replay:

1. **PREEMPT + CAPTURE (CHKDOP, run at the top of every immediate command):** if the pending flag (PENDFLG) is set, READ the pending command's response NOW into the response buffer (draining the wire), and set a second flag RSPNSFLG meaning 'a captured-but-not-yet-delivered response exists'. The immediate command then proceeds on the now-free wire.
2. **DELIVER LATER (IMD, run at the end of every command):** after the immediate command finishes, test-and-clear RSPNSFLG; if set, ALSO test-and-clear PENDFLG, then CALL the registered completion vector (VCTRCPLT) with the captured response buffer — replaying the deferred response to its owner exactly as if the interrupt had delivered it.
3. **THE INTERRUPT FAST PATH (INTRSPNS):** if NO immediate command preempted, the response interrupt handler delivers normally — clear PENDFLG, read the response, JSL the completion vector directly.

The completion vector is registered by the pending command (FDBTALK/FDBRCV store its 3-byte address into VCTRCPLT, whose hi byte was pre-patched with a JML opcode so VCTRCPLT is directly JSL-able). The completion contract is identical on both paths (interrupt-delivered or replay-delivered): 8-bit m,x; the buffer pointer pushed above the return address; RTL out without cleaning the stack.

## DATA MODEL
- PENDFLG (PENDBIT=$80) — a pending async command is in flight.
- RSPNSFLG (RSPNSBIT=$20) — a pending response was captured by a preempting immediate command and awaits replay.
- VCTRCPLT — the registered completion vector (4 bytes: a JML opcode in the hi byte + the 3-byte address), JSL-able.
- RSPNSBUF — the captured response (shared with the framing of `prim.io.adb_command_protocol`).

## INVARIANTS
- TWO FLAGS, TWO PHASES: PENDFLG = 'command in flight'; RSPNSFLG = 'response captured, delivery deferred'. CHKDOP sets RSPNSFLG when it drains a pending response; IMD clears BOTH and replays. Conflating them loses either the response or the gate.
- DRAIN BEFORE PREEMPT: an immediate command MUST drain (CHKDOP) any pending response before touching the wire — the captured bytes are buffered, never discarded.
- REPLAY IS END-OF-COMMAND: the deferred completion vector is CALLed at IMD (after the immediate command), not mid-command — so the completion routine never runs nested inside the immediate transaction.
- IDENTICAL COMPLETION CONTRACT ON BOTH PATHS: whether delivered by the response interrupt (INTRSPNS) or by replay (IMD), the completion vector sees the same calling convention (8-bit m,x; buffer ptr above return addr; RTL, no stack cleanup) — so a device's completion routine is path-agnostic.
- THE VECTOR IS PRE-ARMED JSL-ABLE: VCTRCPLT's hi byte is patched with a JML opcode ($5C) at init so a bare JSL VCTRCPLT jumps long to the registered handler regardless of bank.
- ON A CAPTURE/READ ERROR the pending flag is cleared (don't wedge the gate) and a zeroed response (count=0) is faked rather than taking system death.

## EVIDENCE
CHKDOP (LDA PENDFLAG / BPL EXECMD / JSR READRSPNS / LDA #RSPNSBIT / TSB RSPNSFLAG), IMD (LDA #RSPNSBIT / TRB RSPNSFLAG / BEQ NORSPNSE / LDA #PENDBIT / TRB PENDFLAG / PEA $0000 / PHD / JSL VCTRCPLT), INTRSPNS (TRB FLAGS PENDBIT / RSPNSINT / JSL VCTRCPLT), and the VCTRCPLT JML-opcode pre-patch in INITSKI (LDX #JMLOPCODE / STX VCTRCPLT). The 'fake a response instead of SYSDEATH' (LDA #0 / STA RSPNSBUF) on a bad read is explicit in INTRSPNS.

## PROVENANCE
Steven Glass + Joe Bo (GS/OS 6.0.1 ADB Tool Set / SKI protocol, Tool $09); (C) Apple 1986-1988. MODE-S owned-redrawn. occ. 1.
