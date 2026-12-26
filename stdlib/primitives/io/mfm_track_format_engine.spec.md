# prim.io.mfm_track_format_engine -- CANONICAL SPEC (kernel / spec-only)

TAGS: {level: kernel, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

DOMAIN: io/
**ALGORITHM.** Format one MFM track (1440K, fixed 18 sectors/track, ALWAYS double-sided) by streaming the
full IBM-MFM track layout through the ISM FIFO **synchronized to the physical INDEX pulse**. Sequence:
(1) switch CPU to **1 MHz** (`AND #$7F` on CYAREG) so byte-cell timing is cycle-accurate, preload 2 gap bytes
into the FIFO, turn Write-current on, then (2) **hunt for the index pulse** by polling HndSh low->high
transitions while writing gap bytes (timeout `12500+325` byte-times ? .2s; fail -> NoFmtIndex err $35);
(3) at index, write Gap4a + sync + the **index mark** `$C2 $C2 $C2 $FC` (three `IsmMarkW`, one `IsmDataW`) +
Gap1; then PER SECTOR: Gap3 + sync + **address mark** `$A1 $A1 $A1 $FE` + {cyl, side, sector(1-based), size=2}
+ `STZ IsmCRCW` (auto-CRC) + Gap2 + sync + **data mark** `$A1 $A1 $A1 $FB` + 512x`$FA` fill (the
`fmtFillByte` that tags an Apple-II-formatted disk) + auto-CRC; (4) interleave the logical sector number per
the xlvtab (`mfmFmtSectLp`); (5) at last sector write Gap4b until the NEXT index pulse is seen (close the
track), then stop ACTION (`$18`) and check the trailing HndSh for the underrun bit (`AND #$20`). A subtle
**anti-crosstalk** step: before writing, set the ISM phase register `IsmPhaseW := %11110101` (select the 2 MHz
drive-sense address) so the Index/Tach line setting doesn't bleed RdData->WriteData. **DATA MODEL.** field
sizes gap4a=80/gap1=50/gap2=22/gap3=101/gap4b=1000/sync=12 (from equates), SpliceCnt=16, fmtFillByte=$FA,
marks {$C2$C2$C2$FC index, $A1$A1$A1$FE addr, $A1$A1$A1$FB data}, 18 sectors, size byte=$02 (256x2=512).
**INVARIANTS.** - CPU MUST be 1 MHz for the splice/cell timing window; - the whole track is written in ONE
continuous FIFO stream gated only by HndSh -- any stall mid-track = a bad sector; - index-pulse sync brackets
the track (start at index, close at the next index); - sectors are physically interleaved via xlvtab, written
1-based (MFM) vs 0-based (GCR); - CRC is emitted by the chip (`STZ IsmCRCW`), never computed in software.
**EVIDENCE.** mfmWriteTrk + InitMFMWTrk + the mfmFmtSectLp loop (subroutines.aii). The GCR sibling
(`makesect`/`initwtrk`/`WriteTrk~GCR`, captured below as evidence for an existing prim) builds a sector
*skeleton in RAM* then streams it via the IWM -- a fundamentally different engine (RAM-skeleton + IWM L6
handshake vs FIFO + chip-CRC + index-sync). **RELEVANCE.** understanding the MFM track layout is required
to DECODE a formatted track. occ.1.

## PROVENANCE
AppleDisk 3.5 (AD3.5) ROM driver -- Mike Askins (Unidisk-3.5 base), G.A. (unified Sony/Phoenix 3.5 1985-87), John Arkley (JOA, Rev-3.0 Rev-D IIgs FDHD/SuperDrive + ISM/SWIM MFM 1440K 1988); Apple 1985-91. Owned-redrawn; no byte-copy. (occ. 1)
