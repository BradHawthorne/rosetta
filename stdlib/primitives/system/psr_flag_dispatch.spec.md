# prim.system.psr_flag_dispatch -- CANONICAL SPEC (encode a dispatch selector in the processor status register, branch on flags -- a minimal flag-encoded callback ABI)

**CANONICAL PRIMITIVE:** prim.system.psr_flag_dispatch
**TAGS:** {level: kernel, form: spec-only}  DOMAIN: system/

> MODE-S distillation of the GS/OS 6.0.1 MIDI Tool Set BufDispatcher (midi.buffer.aii + the equ.aii MidiBufJml DP convention). Owned-redrawn. The driver->toolset callback ABI that encodes the selector in the processor flags. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A driver (running on the toolset's DP) needs to call one of a few toolset buffering entry points, cheaply, from interrupt context. The ABI:
1. CALLER (driver): `PEA $XX00` (XX = the function code in the high byte), `PHD` (push the toolset DP), `RTL`. The RTL pops the DP into the bank/PC such that execution resumes at DP offset 1.
2. ENTRY: DP offset 1 holds a fixed `JML BufDispatcher` (the MidiBufJml, mandated at offset 1).
3. DISPATCH: BufDispatcher does `PLP` -- pulling the pushed $XX byte INTO the processor status register (so the function code's bits become the N/V/.../C flags) -- then `PHD` (save the driver's DP) and BRANCHES on the flags: `BMI output` (bit-7 of the code set = an output request), else input; with the CARRY (from the code) distinguishing input-data vs input-error. The chosen codes ($04 = store input byte, $05 = input error [carry set], $84 = request output byte [bit7 set]) are picked so their bit pattern yields the right branches directly.
4. The handler runs, restores the driver DP (`PLD`), and RTLs back to the driver.

## DATA MODEL

- the function code byte (high byte of the PEA): bit-7 = output, bit-0/carry = error, low nybble = the action.
- MidiBufJml: the fixed DP-offset-1 JML to BufDispatcher (the cheap entry point).

## INVARIANTS

- the entry point is a FIXED DP offset (1) -- the driver hardcodes it; the toolset MUST place MidiBufJml there (a fragile-layout invariant shared with dp_code_template_relocate).
- the selector is carried in the PROCESSOR FLAGS (via PLP of the pushed byte), not a register or a table index -- the function codes are bit-patterns chosen for their flag mapping, not arbitrary indices.
- the PLP also restores the interrupt-disable + sets long A/index (the pushed byte's bits include the mode the dispatcher wants) -- a single PLP both selects and sets the CPU mode.
- the driver's DP is saved (PHD) on entry + restored (PLD) on exit so the handler can switch to the toolset variable DP and return cleanly.
- this is an interrupt-context callback: cheap (no table walk), reentrancy handled by the called routines (BufInput/BufOutput), not the dispatcher.

## EVIDENCE

BufDispatcher: `plp` (the comment: 'SEI, CLD, long A and index registers' -- the pushed byte sets the mode + pulls the selector), `phd / bmi output`; input = jsr BufInput, output = jsr BufOutput. The header documents the `PEA $XX00 / PHD / RTL` caller convention + the codes $04/$05/$84. The equ.aii MidiBufJml at DP offset 1 with the 'must be at offset one' note is the fixed entry point.

## PROVENANCE

GS/OS 6.0.1 MIDI Tool Set midi.buffer.aii + midi.equ.aii -- Don Marsh (DM 1987). occ.1. MODE-S; no Apple code copied. Cross-ref prim.io.call_dispatch (the table-based dispatch sibling, occ-bump).

## IMPL (LAYER 2) -- ON DEMAND

asm: a flag_dispatch entry that PLPs a pushed selector byte and branches on N/C to a small fixed set of handlers -- the cheapest interrupt-context callback ABI when the selectors are few and the caller is trusted to choose flag-mapped codes.
