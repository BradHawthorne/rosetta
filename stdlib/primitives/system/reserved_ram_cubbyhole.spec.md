# prim.system.reserved_ram_cubbyhole - CANONICAL SPEC (structural / fixed reserved-RAM anchor + started-sentinel)

TAGS: {level: structural, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Reserve a SMALL FIXED block of system RAM at a hard-coded address (a 'cubbyhole' in a reserved bank) that PERSISTS across the toolset's own startup/shutdown cycles, to anchor the bootstrap state a relocatable toolset cannot otherwise keep: the pointer to its (heap-allocated) direct page, a STARTED sentinel ('awake') every tool entry tests to reject pre-startup calls, a re-entrancy busy flag, and a saved previous interrupt vector. Because the block is at a known fixed location (not a handle), interrupt handlers and self-modified glue reach the toolset's live state with one absolute load -- no handle deref, valid even mid-relocation.

LIFECYCLE:
- BOOT (cold): zero the whole cubbyhole -> awake=0, clearing stale state.
- STARTUP: allocate the real working memory (DP, buffers) on the heap, store the DP pointer INTO the cubbyhole, set awake=nonzero LAST (a half-started toolset still reads not-awake).
- EVERY TOOL CALL: test awake first; if zero return 'not started' before touching anything.
- SHUTDOWN: tear down, then zero the cubbyhole again.

## DATA MODEL
- a fixed absolute address in a reserved bank (here $E11DC4, 12 bytes, bank $E1).
- fields: started-sentinel (awake), the live DP pointer (myDP), busy flag, saved IRQ vector (3 bytes), user-jump slot.
- everything else lives on the heap, reached THROUGH the myDP pointer stored here.

## INVARIANTS
- awake is set LAST in startup, cleared in boot/shutdown -> an interrupted startup is observably not-started (no partial-init dispatch).
- the block is at a FIXED address so ISRs/self-modified DP glue reach it absolutely -- in a bank guaranteed present + reserved.
- the cubbyhole holds only a POINTER to the heap working set, not the set itself (12 bytes 'forever').
- boot zeroing is the canonical 'reset awake' mechanism (a stale awake after a crash would mis-dispatch).

## EVIDENCE
ns.equ: cubbyhole equ $E11DC4 with awake/myDP/busy_Flag/old_vector/userjump at fixed offsets ('My 12 bytes of reserved ram in bank E1 ... forever'). NSBoot/NSShutdown loop-clear 12 bytes. Every tool call opens lda >awake/beq errNotStarted. myDP loaded then tcd to reach the heap set.

## PROVENANCE
MIDI Synth Tool Set (#$23 / Tool035), GS/OS 6.0.1 -- engine + tool calls by the MIDISynth team; dated fixes by Dave Lyons (DAL) 24-Oct-91 / 20-Oct-91 / 10-Oct-91 / 5-Feb-92. Apple Computer 1990-92. Files: MIDISynth.aii, NoteOn.aii, NoteOff.aii, Update.aii, Buffer.aii, Midi.Driver.aii, Midi.Control.aii, Tables.aii, ToolCalls.aii, ns.equ, Note.Macros. (occ. 1; kindred: prim.system.fake_handle_struct)
