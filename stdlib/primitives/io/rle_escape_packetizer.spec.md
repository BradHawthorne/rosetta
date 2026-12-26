# prim.io.rle_escape_packetizer — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.rle_escape_packetizer`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
After a band's pixels are dithered into the 1-bpp linebuffer, scan the printer-ready bytes and emit a minimal command stream: (1) a run of >=N identical bytes becomes a print-REPEATING-data packet (a count + the one byte) rather than N literal bytes; (2) a run of distinct bytes becomes a print-DISCRETE-data packet (a length + the literal bytes); (3) leading/trailing all-blank columns become a position-print-HEAD packet (move the head, print nothing) instead of blank data. The ribbon-band select ESC strings (s_print{yel,mag,cyn,blk,BW}) prefix each color pass. Output is flow-quantum-chunked to the port (writelong splits a long block into OutputFlowQuantum pieces so the async port FIFO never overflows).

## DATA MODEL
the linebuffer (1-bpp printer-ready bytes) + the ESC command vocabulary: ESC-G/escape graphics start, repeat-count headers, position commands, the s_print* ribbon-select strings (e.g. $1B,$4B,$30..$33 = ESC K n select-band). OutputFlowQuantum = the max bytes per port write.

## INVARIANTS
- A repeating run is only worth a packet above a break-even length (the count+byte overhead) - short runs stay literal (the discrete/repeating decision is by run length).
- All-blank head/tail is converted to a head-MOVE, never blank data sent - both saves bandwidth and is faster mechanically (the white-scan feeds this).
- Each color pass is prefixed by its ribbon-select ESC string; a grayscale band uses s_printBW (a no-op select).
- Long output is chunked to OutputFlowQuantum so a single _PrDevWrite never exceeds the port's buffer (writelong's running pointer+length decrement loop).
- The packetizer is the LAST stage before the wire - it operates on already-dithered printer-ready bytes, not pixels.

## EVIDENCE
LQ/imager.aii header ('broken up into sequences of print-discrete-data, print-repeating-data, and position-print-head packets, so as to send less data'); the s_printyel/cyn/mag/blk ESC ribbon-select strings; writelong's OutputFlowQuantum chunking loop (wl_donext / sbc#OutputFlowQuantum); the white-scan (Pwht) feeding head-position skips. The Epson driver's ESC */ESC K bit-image packetizer is the parameterized sibling.

## PROVENANCE
GS/OS 6.0.1 PrinterDrivers LQ/imager.aii + Epson/epson.asm (Jason Harper + Ben Koning, (c)1989 Apple). The device-command RLE root. occ.6 (all raster drivers, ESC vocabulary parameterized per printer).
