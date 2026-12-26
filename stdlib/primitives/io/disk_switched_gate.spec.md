# prim.io.disk_switched_gate -- CANONICAL SPEC (structural / asm)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

> prim.io.disk_switched_gate -- the GS/OS disk-switched (media-change) handshake from the driver side

## ALGORITHM (language-neutral)
GS/OS requires a block driver to report a media change so the FST re-validates the volume. This driver implements it with a single present-flag (AreWeHere): on the FIRST Read/Write/Control after a (re)load (AreWeHere clear), the driver (1) calls SET_DISKSW ($01FC90, the system service that flags the switch to the FST), (2) sets AreWeHere, and (3) returns drvr_disk_sw WITHOUT doing the I/O -- forcing the caller to re-mount. Subsequent calls (AreWeHere set) proceed. Independently, GetDeviceStatus reflects the switch in the returned STATUS WORD: if AreWeHere is clear it sets the disk_switched bit (StatusWord+1) so a polling client sees the change. Shutdown clears AreWeHere so the next load re-arms the switch (a fresh load == a new disk presentation).

## DATA MODEL
AreWeHere (the present/armed flag); SET_DISKSW (the system-service vector $01FC90); drvr_disk_sw (the error); the DIB status word + its disk_switched bit.

## INVARIANTS
- the disk-switched signal is one-shot per (re)load: the first post-load data call returns drvr_disk_sw and arms; subsequent calls proceed.
- the signal is asserted BEFORE any I/O on that first call (the caller must re-mount before trusting a transfer).
- the status-word disk_switched bit and the AreWeHere flag agree (both derive from the same present state).
- Shutdown re-arms (clears AreWeHere) -- a re-load is a new disk presentation by contract, even for the same RAM disk.

## EVIDENCE
Read/Write prologue: lda AreWeHere/bne @WereHere / jsl SET_DISKSW / inc AreWeHere / lda #DrvrDiskSw / brl ...Error2 . Control prologue: same. GetDeviceStatus: lda AreWeHere/bne NotSwitched / lda #StatusWord+1 (set disk_sw) ... NotSwitched lda #StatusWord. Shutdown: stz AreWeHere. The DrvrDiskSw equ $002E.

## PROVENANCE
RAM5 driver -- Matt Deatherage (1990-92), Dave Lyons (DAL), Steve Stephenson (SS), J.C.Mourey (JCM); Apple 1990-93. Owned-redrawn; no Apple code copied. (occ. 1)
