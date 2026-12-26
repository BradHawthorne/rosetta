# prim.io.interrupt_event_source — CANONICAL SPEC (the ISR -> event-queue producer)

**CANONICAL PRIMITIVE:** `prim.io.interrupt_event_source`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 Event Manager interrupt handlers. Owned-redrawn.
> The PRODUCER half of `prim.io.event_queue`: a hardware/firmware interrupt vector that synthesizes an
> EventRecord and posts it. The async-input sibling of `prim.io.async_callback_vector` (registration).

## ALGORITHM (language-neutral, owned-redrawn)

A family of interrupt service routines, each installed by SAVING the original system vector then writing its own (the standard save-orig-install bracket — see `patch_vector_intercept`; vectors $0C VBL, $0D mouse, $0F keyboard, $12 desk-accessory, $13 flush-buffer). Each ISR runs in the interrupt's processor mode, normalizes to 16-bit, reads the raw hardware/firmware state, MAPS it to an event, and tail-posts it through the manager's own PostEvent (a `_PostEvent` toolcall from inside the ISR), then restores 8-bit mode and exits RTL with carry clear (the not-claimed convention so other handlers in the chain still run).

Four producer shapes:
- LEVEL->CODE (keyboard): read the keypress latch + modifier latch + strobe-clear; build the modifiers word; choose KeyDown vs AutoKey by the repeat bit; run the key through translation (deadkey_xlate); post (or, if the translator swallowed a dead key, discard the 4 pushed words and post nothing).
- EDGE-DETECT (mouse): call the firmware ServeMouse/ReadMouse2, compare the NEW button bits against the PREVIOUS state byte (EMBStat), and post a MouseDown/MouseUp ONLY on a transition (XOR of prev vs cur per button); always CUpdate the cursor position. The previous-state byte is the edge-detector's memory.
- POLLED EDGE (heartbeat MouseTask): a SetHeartBeat task that fakes a ServeMouse result by re-reading the mouse, synthesizes movement/button interrupt bits if the polled state changed, and re-enters the mouse ISR's common tail (Mouse2) — turning a poll into the same edge-detect post path.
- FIXED-EVENT (desk-accessory, flush-buffer): post a constant event ($0A DeskAccessory) or invoke a queue op (FlushEvents of key/auto-key) with no state read.

A build-flag (`midi`) optionally injects `MIDIInputPoll` at the time-consuming points of each producer so a co-resident driver can service its UART without SCC overrun — the producer is parameterized by an optional co-operative poll.

## DATA MODEL

- per-vector saved-original storage (MouseAdrs/KBAdrs/DAAdrs/FBAdrs/VBLAdrs, 4 bytes each).
- the edge-detector memory: EMBStat (previous button-status byte), EMXPos/EMYPos (last cursor).
- the install/uninstall pairs the IRQ-source enable/disable (IntSource) and the keyboard-buffering FDB command, gated on the pre-init state (KBOn/VBLOn/KBufOn) so shutdown restores exactly the pre-startup hardware config.

## INVARIANTS

- an ISR posts via the SAME PostEvent path an application would call — the producer never bypasses the queue discipline (so SysEventMask, AutoKeyLimit, and corruption guards all apply to interrupt-sourced events).
- the mouse producer posts on a button TRANSITION only (prev XOR cur), never on a level — this is what makes MouseDown/MouseUp exactly-once.
- an ISR exits carry-CLEAR (not-claimed) so a chained handler still runs; it restores the entry processor mode (8-bit) exactly.
- shutdown restores each saved vector AND the pre-init IRQ-enable / keyboard-buffer state (state captured at startup: KBOn/VBLOn/KBufOn) — additive-never-subtractive on the system's interrupt config.
- the keyboard producer may post ZERO events (a swallowed dead key) — the post is conditional on the translator's carry.

## EVIDENCE

em.asm EMStartUp installs Mouse/KeyBoard/DeskAcc/FlushBuf/IRQ_Heart via SetVectorGlue after GetVectorGlue-saving the originals; the Keyboard PROC builds the event and `_PostEvent`s (BadKey discards 4 words on a swallowed deadkey); the Mouse PROC + CheckBtns is the prev-vs-cur (EMBStat asl/xba/lsr) edge-detect posting MouseDown/MouseUp; MouseTask is the heartbeat poll faking interrupt bits and `jmp Mouse2`; DeskAcc posts a constant $0A; FlushBuf calls _FlushEvents; EMShutDown SetVectorGlue-restores all five and conditionally disables IntSource/FDB by the saved KBOn/VBLOn/KBufOn flags. `IF midi=1` guards the MIDIInputPoll injections.

## PROVENANCE

GS/OS 6.0.1 Event Manager em.asm — Cheryl Ewy, Joe Bo (ADB-only mouse startup), Mark Cecys (MIDI poll injection), Dave Lyons. (C) Apple 1985-1992. No Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the producer family parameterized by {raw-read, event-map, edge-memory}. A modern input path (USB HID / other event sources) IS a new instance of this producer feeding the same queue — the spec is the contract a new source must honor.
