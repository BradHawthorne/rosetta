/**
 * @file dumpiigs.h
 * @brief I-DUMPOBJ — record-level OMF object dumper (public surface).
 *
 * Phase-0 instrument from m0/ROSETTA_MASTER_PLAN.md (item I-DUMPOBJ). READ-ONLY:
 * it emits NO object bytes and links no segments. Its single job is to decode an
 * OMF object/load file's raw record stream and pretty-print every record
 * {offset, opcode, name, decoded-fields}, with a real EXPR ($EB family) postfix
 * opcode-tree walk and a SUPER ($F7) page-list walk.
 *
 * SINGLE-DECODER DISCIPLINE (cc65 method B4) — the INTENT: the record NAME comes
 * from the S-CODEC unified table (omf_record_name), the same table the linker's
 * read switch routes through, so the dumper and the linker cannot disagree on
 * the opcode set; and the body stride logic mirrors the liblink reader, so a
 * record the linker can stride over is a record the dumper can decode.
 *
 * THE INTENT IS NOT CURRENTLY MET. The 2026-08-28 audit found three record types
 * on which the three OMF readers in this repository disagree outright (ledger
 * L65-02), and one framing divergence that makes this dumper unable to decode its
 * own toolchain's output (DMP-01):
 *
 *   $E7 GEQU  dump.c:335 and liblink.c:715 read
 *               name + type + priv + value(4)
 *             lib65816/src/omf.c:1322 reads
 *               name + 2 + len(1) + value(len)
 *   $E8 MEM   dump.c:350 treats it as a Pascal label
 *             liblink.c:775 has NO handler and abandons the segment
 *             omf.c:1347 reads a u32
 *   $F0 EQU   dump.c and liblink.c stride it correctly
 *             omf.c:1504 has NO handler, skips one byte, and then re-parses the
 *               equate's NAME TEXT as records — silent data corruption for any
 *               foreign object containing an EQU
 *
 * $EB EXPR: all three readers parse `$EB len op_size <expr>` while the wire
 * format is `$EB numbytes <expr>`. This file's own test admits the divergence
 * ("the EXPR record uses the house framing"). Measured consequence: 104 of 1375
 * objects under build/ and apps/asmiigs/tests/integration/ report aborted=true,
 * every one of them because of $EB — including this toolchain's own crt0.omf.
 *
 * Also unread by all three: NUMLEN, LABLEN and VERSION. Every number is
 * hard-coded 4-byte and every label hard-coded Pascal, so LABLEN != 0 mis-parses
 * entirely and NUMLEN != 4 desynchronises immediately; a v1 DATA segment is
 * silently classified as CODE because v1 KIND is read from $14.
 *
 * The structural fix is one decoder used by all three, not three hand-maintained
 * copies — they have already drifted once and will again. Tracked as L65-01,
 * L65-02 and DMP-01 in docs/internal/AUDIT_2026-08-28_LEDGER.md.
 */

#ifndef DUMPIIGS_H
#define DUMPIIGS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DUMP_MODE_TEXT = 0,   /* human-readable, one record per line */
    DUMP_MODE_JSON,       /* machine-diffable JSON array of segments/records */
    DUMP_MODE_HISTOGRAM   /* stable JSON {opcode->count} per-file (ctest baseline) */
} dumpiigs_mode_t;

/* Dump one in-memory OMF file image to `out`.
 *   label : a stable name printed in JSON/histogram (e.g. the basename).
 *   data/size : the raw OMF bytes.
 * Returns 0 on a fully-strided dump, non-zero if any segment body could not be
 * fully traversed (truncated / unknown encoding) — a FINDING, reported, never a
 * crash. The histogram/JSON is still emitted for the part that did decode. */
int dumpiigs_dump_mem(const char *label, const uint8_t *data, size_t size,
                      dumpiigs_mode_t mode, FILE *out);

/* Convenience: slurp a file and dump it. Returns 0 on success, 2 if the file
 * cannot be read, else the dumpiigs_dump_mem stride result. */
int dumpiigs_dump_file(const char *path, const char *label,
                       dumpiigs_mode_t mode, FILE *out);

#ifdef __cplusplus
}
#endif

#endif /* DUMPIIGS_H */
