# prim.io.ism_fifo_codec -- CANONICAL SPEC (kernel / spec-only)

TAGS: {level: kernel, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

DOMAIN: io/
**LAYER-1 SPEC -- ALGORITHM.** The control protocol for the **ISM** (Integrated Sander Machine) half of the
**SWIM** chip -- the IIgs FDHD/SuperDrive MFM controller -- reached through the SAME 16 soft-switch addresses as
the IWM (`IWM=$C0E0`, in bank $E1) but RE-FUNCTIONED: when ISM is selected the 16 addresses become a small
register file `{DataW/R, MarkW/MarkR, CRCW/CorrR, ConfigW/ParmsW/ParmsR, PhaseW/R, SetupW/R, Mode0W/Mode1W/
ModeR, HndShR}` (write/read pairs at fixed offsets; `IsmCRCW=IWM+2` if action=1 else `IsmConfigW=IWM+2`, the
offset's meaning gated by the ACTION mode bit). Bytes move through a **2-deep FIFO** gated by the HANDSHAKE
register: the canonical inner loop is `BIT IsmHndShR / BPL *-3` (bit 7 = "byte available" on read / "space
available" on write) then `LDA IsmDataR` or `STA IsmDataW`. Mode is set by `Mode0W`/`Mode1W` bitfields:
`$18`->clear WRITE+ACTION, `$08`->start READ ACTION, `$10`->enable WRITE (action off), `$01`->toggle a FIFO-clear
bit. The **load-bearing taps**: writing a byte to `IsmMarkW` emits an *MFM mark byte* (special clock pattern,
e.g. `$A1`/`$C2`), distinct from `IsmDataW` which emits an ordinary data byte -- same FIFO, different encoder;
and a **dummy store to `IsmCRCW` writes the running 2-byte CRC automatically** (`STZ IsmCRCW` ? the chip
appends both CRC bytes). On read, after the payload, two reads of `IsmDataR` fetch the 2 CRC bytes and a read
of `IsmErrorR` (masked `%00100010`) reports CRC + other errors; the error register is cleared by a *read*
(`BIT IsmErrorR`) before each action. **DATA MODEL.** The register map (DataW/R+0/+8, MarkW/R+1/+9, CRCW/
ConfigW+2, CorrR+8, ParmsW+3/R+11, PhaseW/R+4/+12, SetupW/R+5/+13, Mode0W+6/Mode1W+7/ModeR+14, HndShR+15);
mode bytes $18/$08/$10/$01/$20/$B8/$40; HndSh bit7=ready, bit6=2nd-FIFO-empty (`BVS`/`BVC` on $40 = underrun
detect); ErrorR mask %00100010 (CRC+other). **INVARIANTS.** - all ISM access is bank $E1; - clear ErrorR (a
read) before starting any ACTION; - the HndSh handshake MUST gate every FIFO byte -- no blind store/load (a
miss = under/overrun = corrupt sector); - `IsmCRCW` store is a COMMAND not data (it injects 2 CRC bytes); -
MarkW vs DataW select the MFM mark-vs-data encoder for the SAME byte; - `$18` (clear ACTION+WRITE) is the
"stop" idiom that MUST bracket the end of every read/write/format action. **EVIDENCE.** mfmRdAddr/mfmReadData
(read.aii), mfmWriteData/mfmWriteTrk (write.aii/subroutines.aii) all share this exact FIFO/handshake/mark/CRC
protocol; JOA's "per mac mRdAddr" comments document the FIFO-clear toggle; the dummy `STZ IsmCRCW` "This dummy
store writes 2 CRC bytes!!!" comment is explicit. **RELEVANCE.** This is the *second* disk controller
one must understand to decode a real IIgs's 1440K access -- the IWM/GCR contract (already captured)
is only the 800K half. **PROVENANCE.** JOA Rev-3.0 SuperDrive path, Aug-1988. occ.1, MODE-S owned-redrawn.
**LAYER-2 IMPL (on demand).** `io/ism_fifo_codec.macros.asm`: `_IsmStop`/`_IsmStartRead`/`_IsmStartWrite`/
`_IsmFifoPut reg`/`_IsmFifoGet`/`_IsmMarkPut`/`_IsmEmitCRC`/`_IsmClrErr` leaves.

## PROVENANCE
AppleDisk 3.5 (AD3.5) ROM driver -- Mike Askins (Unidisk-3.5 base), G.A. (unified Sony/Phoenix 3.5 1985-87), John Arkley (JOA, Rev-3.0 Rev-D IIgs FDHD/SuperDrive + ISM/SWIM MFM 1440K 1988); Apple 1985-91. Owned-redrawn; no byte-copy. (occ. 1)
