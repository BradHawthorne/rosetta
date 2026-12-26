# prim.io.swim_mode_handshake -- CANONICAL SPEC (kernel / spec-only)

TAGS: {level: kernel, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

DOMAIN: io/
**ALGORITHM.** The SWIM chip multiplexes an IWM and an ISM behind the same 16 addresses; flipping between them
is a documented **register "tap dance"** that the chip's mode-detect FSM recognizes. SelectISM: deselect the
IWM drive enable, `BIT l7clr` (ensure not in write), then write a fixed FAST/SLOW/FAST/FAST sequence of mode
bytes (`$4F`->`l6set`, then `l7set`,`l7set`,`EOR #$40` toggles to `l7set` x4) -- the *sequence itself* is the
unlock key -- then mark MFMflag bit6 (ISM-enabled). EnableISM (after SelectISM): assert `IsmSetupW := %00100010`
(EN3.5 low ? 15.6672 MHz FCLK), clear ACTION+WRITE (`$18`->Mode0W), `IsmConfigW := $40` (timer for 15 MHz FCLK),
`Mode1W := $20` (HDSEL = ISM-mode indicator). DeSelectISM: `$B8`->Mode0W then `$40`->Mode0W (reset DrvEnable/
HDSEL/Write/Action), clear MFMflag bit6, `BIT l7clr/l6clr` (IWM back to read), then re-select the drive via
the IWM enables. DisableISM: zero the Setup register (FCLK back to 7.16 MHz), `STZ IsmConfigW`, HDSEL=0.
**The keystone invariant:** after every Select/Deselect the **drive must be re-enabled immediately**
(`Mode1W := DrivSelBit | $80` for ISM, `EnblDrivX` for IWM) because deselecting starts the drive's own
hardware timeout timer -- a slow tap dance would let the drive spin down mid-operation. SetIWMmode (the IWM
side) does the inverse: deselect, arm L6, spin until the enables drop (`l7clr AND #$20`), then write the mode
and spin-verify the low-5-bit readback (this is the `glitch_safe_mode_write` sibling -- fold). **DATA MODEL.**
MFMflag (b7=MFM-volume, b6=ISM-enabled), DrivSelBit[2]={$02,$04}, FCLK 7.159 vs 15.6672 MHz, the `$4F`/EOR-$40
unlock bytes, CYAREG bit7 = fast/slow. **INVARIANTS.** - re-enable the drive after EVERY mode flip (defeat the
spin-down timer); - the tap-dance byte sequence is exact and ordered; - bank $E1 throughout; - MFMflag tracks
both the volume kind (b7) and the chip selection (b6) independently. **EVIDENCE.** SelectISM/EnableISM/
DeSelectISM/DisableISM/SetIWMmode/SelectIWM (subroutines.aii). **DECODER RELEVANCE.** any agent decoding the
same 16 disk-port addresses must KNOW when the host has flipped IWM<->ISM (the same addresses mean different
things in each mode) -- this state machine is exactly what such a decoder must mirror. occ.1.

## PROVENANCE
AppleDisk 3.5 (AD3.5) ROM driver -- Mike Askins (Unidisk-3.5 base), G.A. (unified Sony/Phoenix 3.5 1985-87), John Arkley (JOA, Rev-3.0 Rev-D IIgs FDHD/SuperDrive + ISM/SWIM MFM 1440K 1988); Apple 1985-91. Owned-redrawn; no byte-copy. (occ. 1)
