# prim.io.adb_srq_poll_ring — CANONICAL SPEC (the ADB SRQ round-robin device poll ring with MRU bias + spurious-SRQ recovery)

**CANONICAL PRIMITIVE:** `prim.io.adb_srq_poll_ring`
**TAGS:** `{level: manager, form: spec-only}`  DOMAIN: `io/`

> MODE-S owned-redrawn distillation of GS/OS 6.0.1 ADB tool set SRQ (Service ReQuest) handling. No Apple code copied. The contract for fairly polling a dynamically-registered set of devices that share one SRQ (request) line.

## ALGORITHM (language-neutral)
Many ADB devices share ONE Service-ReQuest line. When a device wants attention it pulls SRQ; the controller cannot tell WHICH device, so the host must POLL the registered devices in turn. This primitive is the registration table + the fair round-robin poller + the spurious-SRQ recovery.

**REGISTER (SRQPL — add device to the poll ring):** first PROVE the device exists by sending an FDB Talk to its ID register (3) and checking the response is non-zero (NODEVERR if no device answers). If a command was pending, drain its response first WITHOUT clobbering the real response buffer (the ID probe slides the direct page by 10 bytes via TDC/ADC #$000A/TCD so its response lands in a SCRATCH region, then slides back — a clever DP-window trick to read a second response without disturbing the first). If room (SRQNUM < SRQMAX=16 devices), append a 4-byte table entry: byte 0 = FDB address|register, bytes 1..3 = the device's completion-vector address. Reset the poll pointer + MRU.

**POLL (INTSRQ — the SRQ interrupt handler):** on each SRQ interrupt, if a command is already pending, ignore (the in-flight command will surface any data). Otherwise advance SRQPTR round-robin (wrap to 0 at SRQNUM), set the completion vector to the SRQ-completion routine, and fire an FDB Talk-poll at the next device's address (set PENDFLG). SRQCNT counts devices polled since the MRU device last returned data; when SRQCNT underflows (all devices polled, none responded) -> the OFFLIST spurious-SRQ recovery.

**MRU BIAS (SRQCPLT — the poll completion):** when a polled device returns data (response count != 0), record it as the Most-Recently-Used device (SRQMRU), reset SRQCNT to SRQNUM (a full new sweep budget), and CALL that device's completion vector (pushed onto the stack as an RTL target). A device that just spoke is favored to be re-polled.

**SPURIOUS-SRQ RECOVERY (OFLIST):** if a full sweep finds no responder, some device is asserting SRQ when it shouldn't. Disable SRQ on ALL device addresses EXCEPT the keyboard (address 2) via FDB DisSRQ commands, then RE-ENABLE SRQ only for the devices in the registered ring via FDB EnSRQ. This quiesces a misbehaving unregistered device. Then reset the pointer to the MRU device and the count to a full sweep.

**REMOVE (SRQRMV):** find the entry by FDB address; if found, slide the rest of the 4-byte entries up over it (a delete-by-compaction), decrement SRQNUM. BUSYERR if a command is pending (don't mutate the ring mid-transaction).

## DATA MODEL
- SRQTBL: an array of 4-byte entries, one per registered device: { byte FDB-address|register; 3-byte completion-vector address (lo,mid,bank) }.
- SRQMAX = 16 (max devices, addresses 1..16).
- SRQNUM: count of registered devices.
- SRQPTR: the round-robin cursor (1..SRQNUM), advanced each poll.
- SRQMRU: the most-recently-responding device index (the bias target).
- SRQCNT: devices polled since the MRU device last returned data (the all-polled-none-responded detector; reset to SRQNUM on a hit).
- FDB command masks: TALKCMD=$C0 (talk poll), IDREG=$F0 (read ID reg 3), DISSRQ=$70, ENSRQ=$50.

## INVARIANTS
- A DEVICE IS PROVEN-PRESENT BEFORE REGISTRATION: SRQPL sends an FDB Talk to ID register 3 and requires a non-zero response, else NODEVERR — you cannot register a phantom.
- THE ID-PROBE MUST NOT CLOBBER A PENDING RESPONSE: the probe slides the direct page +10 bytes so its own response lands in scratch, then slides back; the real pending-command response buffer is preserved.
- THE RING IS FAIR + MRU-BIASED: SRQPTR advances round-robin (wrap at SRQNUM); a device that returns data becomes SRQMRU and resets SRQCNT to a full sweep, so it is re-polled first — favoring an active device without starving the others.
- ALL-POLLED-NONE-RESPONDED TRIGGERS RECOVERY: when SRQCNT exhausts a sweep with no data, the spurious-SRQ recovery runs (disable-all-but-keyboard, re-enable-the-ring). The KEYBOARD (address 2) is NEVER disabled (it must always be able to interrupt).
- AN SRQ DURING A PENDING COMMAND IS IGNORED: INTSRQ returns immediately if PENDFLG is set (the in-flight command owns the wire).
- THE RING IS NOT MUTATED MID-TRANSACTION: SRQRMV returns BUSYERR if a command is pending; registration resets the pointer/MRU so a poll-in-progress is restarted cleanly.
- REMOVE IS DELETE-BY-COMPACTION: the 4-byte entries above the removed one slide down to keep the table dense (no tombstones).

## EVIDENCE
SRQPL/SRQRMV/CLRSRQTBL/INTSRQ/SRQCPLT/OFLIST/ANYMORE/GETIND/RSTSRQ read in full: the ID-register existence probe (ORA IDREG / JSR SDATA / response check BEQ ERRNODEV), the DP-slide-to-scratch trick (TDC/ADC #$000A/TCD around READRSPNS then SBC #$0009/TCD back), the 4-byte entry layout (STA SRQTBL,X address then +1/+2/+3 the completion vector), the round-robin advance (INC SRQPTR / CMP SRQNUM / wrap), the MRU bias (SRQCPLT: STA SRQMRU, restore SRQCNT=SRQNUM), the OFLIST keyboard-skip (CMP #2 / BNE NXTDEV / DEC A), and the disable-all-then-re-enable-ring sweep (DISSRQ then ENSRQ loops). The SRQMAX=16, TALKCMD/IDREG/DISSRQ/ENSRQ masks are equates.

## PROVENANCE
Steven Glass + Joe Bo (GS/OS 6.0.1 ADB Tool Set / SKI protocol, Tool $09); (C) Apple 1986-1988. MODE-S owned-redrawn. occ. 1.
