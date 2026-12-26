# prim.system.print_record_metrics_model — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.print_record_metrics_model`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
The print record (app-owned memory) holds page-setup state; the driver isolates the rest of itself from its contents via exclusive Get*/Set* accessors. EVERY Set runs a CALCULATION pass before completing that recomputes the derived rectangles so the record stays self-consistent. The calc: get x/y resolution (pixels/inch) from orientation; if reduction, scale the resolutions; divide by 3 to convert Imaging->rPage resolution; look up paper_x/paper_y/gap (inches) from a paper-type table; rPaper = physical page dims (with rPage's first point as origin, so rPaper's first point is negative); rPage = rPaper minus margins (a horizontal equate border + a vertical computed border); landscape EXCHANGES x and y in both rects. Three unit systems coexist: rPaper (physical pixels), rPage (the printable area the APP sees), and Imaging (rPage scaled UP by the quality factor, e.g. 3x for 'better'). ConvertImgToRPageSize / ConvertRPageToImgSize are the exclusive translators between rPage and Imaging.

## DATA MODEL
the print record (wDev/quality/orientation/reduction/paperType/...); the paper-type dimension table (letter/legal/A4/envelope x,y,gap in inches); rPaper (physical rect), rPage (printable rect, origin-normalized), the Imaging size (rPage x quality-scale). Resolution constants per orientation.

## INVARIANTS
- The print record is NEVER modified directly - only via Get*/Set*; a Set always recalcs so the record is self-consistent on every read (the accessor-with-recalc invariant).
- rPage's first point is the ORIGIN (0,0); rPaper's first point is therefore NEGATIVE (the margin offset) - the app coordinate system is the printable area.
- Landscape exchanges x and y in BOTH rPaper and rPage - orientation is a coordinate swap, not a separate code path.
- Imaging units = rPage units x the quality scaling factor (1x standard, up to 3x 'better') - the imager renders at Imaging resolution and the printer reduces; the two converters are the ONLY bridge between the unit systems.
- Reduction multiplies the resolution (more pixels per inch) so a reduced page fits more content - reduction is a resolution scale, applied before the /3 Imaging->rPage divide.
- Paper dimensions come from a TABLE keyed by paper type - so adding a paper size is a table row (the page length for form-feed is the table's vertical dim).

## EVIDENCE
LQ/metrics.aii the model comment block (the Get/Set-with-recalc, the rPaper/rPage/Imaging definitions, the calc steps, the landscape x/y exchange, the ConvertImgToRPageSize/ConvertRPageToImgSize converters), the paperTypeUsaLetter default + SetReduction, the ConvertImgToRPageSize used in printloop for the SCB list length.

## PROVENANCE
GS/OS 6.0.1 PrinterDrivers LQ/metrics.aii (Ben Koning, (c)1989 Apple). The page-geometry/metrics root. occ.4 (each modern driver has a metrics unit; the IW/Epson have the older equivalent).
