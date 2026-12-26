# prim.io.sense_priority_encode -- CANONICAL SPEC (structural / spec-only)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

DOMAIN: io/
**ALGORITHM.** Read the drive's status sense lines and collapse them into a single priority-encoded
(error-code, mount-needed, online) verdict. (a) **EnblnSens:** enable the drive, snapshot the prior volsts
into `priorsts` (for online/offline-transition detection), then walk a small `sensbit[]`/`statbit[]` table --
for each of {WPROT, DIP, EJCT} read the sense line via the IWM link's read_bit and EOR the corresponding
status bit (VSWRPROT/VSOFFLINE/VSEJCTED) into volsts (a preset-then-EOR so a clear line resets the bit).
(b) **SensnChk** then applies a fixed PRIORITY TRUTH TABLE keyed on {R/W mode (carry), DIP, DSW (disk-
switched), WP, voltype-known} producing the documented 9-row outcome: `Offline ($2F)` or `DiskSwitched ($2E,
extended-cmd only)` highest, then `WriteProtect ($2B)` (write mode only), then `Mount-needed` (N flag) if
voltype unknown, else clean online. The encoding is carried in the FOUR result channels C/A/N/V (carry=error,
A=errcode, N=mount-flag, V=/DIP) so one call serves status, read, write, and format. ClearDSW resets the
disk-switched latch (`ejct_reset` write_bit) and substitutes `$2E` only for extended commands.
**DATA MODEL.** volsts bits {b7=ejected, b6=offline, b5=wrprot, b0-4=voltype}; sensbit={WPROTADR,DIPADR,
EJCTADR}; statbit={VSWRPROT,VSOFFLINE,VSEJCTED}; priorsts (transition history); the 9-row C/A/N/V table.
**INVARIANTS.** - the preset-`VSwrprot`-then-EOR trick makes a clear sense line RESET the status bit in one
pass; - priority order is Offline>DSW>WP>Mount>Online and is mode-and-command-class dependent; - DSW maps to
`$2E` only under an extended command, else it's swallowed/reported as Offline. **EVIDENCE.** EnblnSens/SensX/
SensnChk/ClearDSW + the documented truth table comment block (subroutines.aii). Not in any sibling
(the GS/OS appledisk35 specs cover seek/read/blockmap, not the sense-priority collapse).

## PROVENANCE
AppleDisk 3.5 (AD3.5) ROM driver -- Mike Askins (Unidisk-3.5 base), G.A. (unified Sony/Phoenix 3.5 1985-87), John Arkley (JOA, Rev-3.0 Rev-D IIgs FDHD/SuperDrive + ISM/SWIM MFM 1440K 1988); Apple 1985-91. Owned-redrawn; no byte-copy.
