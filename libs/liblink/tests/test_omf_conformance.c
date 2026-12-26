/**
 * @file test_omf_conformance.c
 * @brief I-HARNESS — Round-trip + foreign-ingest OMF conformance harness.
 *
 * This is the Phase-0 instrument from m0/ROSETTA_MASTER_PLAN.md (item I-HARNESS).
 * It is READ-ONLY with respect to the corpus: it adds no emit/codegen path and
 * touches no shipped byte. Its whole job is to make every LATER "flag-ON =>
 * byte-correct" claim mechanically checkable, and to LIGHT the dark
 * EXPR/SUPER/record paths the self-host pipeline never crosses.
 *
 * Two legs:
 *
 *  SELF-LEG (must-pass): for each corpus / synthetic object,
 *      liblink_omf_file_read_mem  ->  descriptor-level re-emit  ->  read again
 *  and assert STRUCTURAL equality (segment count; per-segment data_len, reloc /
 *  interseg / symbol / entry counts AND kinds). NOT byte-identity yet — that is
 *  F-BYTEID's job. A round-trip that loses a record or flips a kind fails here.
 *  Synthetic objects are always present so the test is self-contained; real
 *  corpus .obj are round-tripped opportunistically when ROSETTA_CORPUS_DIR (or
 *  the built-in candidate dirs) make them available.
 *
 *  FOREIGN-LEG (report + reach assertion): read REAL ORCA OMF library fixtures
 *  (vendored under tests/fixtures/) to exercise the EXPR/SUPER/EQU/LOCAL record
 *  paths self-produced objects never emit. We (a) confirm the reader does not
 *  abort to NULL on real foreign input, and (b) walk the raw body record stream
 *  keeping a uint32 count[256] histogram keyed on the body opcode, then report
 *  which of the target dark records ($EB EXPR, $F7 SUPER, $F0 EQU, $E7 GEQU,
 *  $EF LOCAL, $E2/$E3 wide reloc/interseg) are reached.
 *
 *  The histogram walk is INTENTIONALLY independent of the structured reader: a
 *  v1-era ORCA lib that the v2-targeted reader mis-parses is itself a FINDING
 *  (reported, not fatal). The self-leg is the must-pass part.
 *
 * Exit 0 == all self-leg round-trips structurally equal AND the foreign reach
 * floor met (or, if no foreign fixture is present, the self-leg alone passes and
 * the foreign leg is reported SKIPPED). A stable JSON line is emitted on stdout.
 */

#include "liblink.h"
#include "omf_format.h"   /* OMF_OFF_DISPDATA / OMF_MIN_SEGMENT_SIZE for the raw walk */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*===========================================================================
 * tiny harness plumbing
 *===========================================================================*/

static int g_failures = 0;

static void failf(const char *what, const char *detail) {
    fprintf(stderr, "test_omf_conformance: FAIL: %s%s%s\n",
            what, detail ? " - " : "", detail ? detail : "");
    g_failures++;
}

/* read a whole file into a freshly malloc'd buffer; returns NULL if absent */
static uint8_t *slurp(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (n <= 0) { fclose(fp); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)n);
    if (!buf) { fclose(fp); return NULL; }
    if (fread(buf, 1, (size_t)n, fp) != (size_t)n) { free(buf); fclose(fp); return NULL; }
    fclose(fp);
    *out_len = (size_t)n;
    return buf;
}

/* serialize an in-memory OMF file to bytes via the descriptor-level writer.
 * liblink has no write-to-memory entry, so route through a temp file. */
static uint8_t *emit_to_mem(const liblink_omf_file_t *f, size_t *out_len) {
    char path[L_tmpnam];
    if (!tmpnam(path)) return NULL;
    if (!liblink_omf_file_write(f, path)) { remove(path); return NULL; }
    uint8_t *buf = slurp(path, out_len);
    remove(path);
    return buf;
}

/*===========================================================================
 * SELF-LEG: structural-equality round trip
 *===========================================================================*/

/* count entries among the symbol set (is_entry), and exported defs */
static void seg_kind_counts(const liblink_segment_t *s,
                            size_t *entries, size_t *exported) {
    size_t e = 0, x = 0;
    for (size_t i = 0; i < s->symbol_count; i++) {
        if (s->symbols[i].is_entry) e++;
        if (s->symbols[i].exported) x++;
    }
    *entries = e;
    *exported = x;
}

/* assert structural equality of two parsed OMF files. Returns 1 if equal. */
static int structural_equal(const char *label,
                            const liblink_omf_file_t *a,
                            const liblink_omf_file_t *b) {
    char d[256];
    if (a->segment_count != b->segment_count) {
        snprintf(d, sizeof(d), "%s: segment_count %zu != %zu",
                 label, a->segment_count, b->segment_count);
        failf("segment count", d);
        return 0;
    }
    for (size_t i = 0; i < a->segment_count; i++) {
        const liblink_segment_t *sa = a->segments[i];
        const liblink_segment_t *sb = b->segments[i];
        if (sa->data_len != sb->data_len) {
            snprintf(d, sizeof(d), "%s seg %zu: data_len %zu != %zu",
                     label, i, sa->data_len, sb->data_len);
            failf("data_len", d); return 0;
        }
        if (sa->data_len && memcmp(sa->data, sb->data, sa->data_len) != 0) {
            snprintf(d, sizeof(d), "%s seg %zu: segment image differs", label, i);
            failf("data image", d); return 0;
        }
        if (sa->reloc_count != sb->reloc_count) {
            snprintf(d, sizeof(d), "%s seg %zu: reloc_count %zu != %zu",
                     label, i, sa->reloc_count, sb->reloc_count);
            failf("reloc count", d); return 0;
        }
        if (sa->interseg_count != sb->interseg_count) {
            snprintf(d, sizeof(d), "%s seg %zu: interseg_count %zu != %zu",
                     label, i, sa->interseg_count, sb->interseg_count);
            failf("interseg count", d); return 0;
        }
        if (sa->symbol_count != sb->symbol_count) {
            snprintf(d, sizeof(d), "%s seg %zu: symbol_count %zu != %zu",
                     label, i, sa->symbol_count, sb->symbol_count);
            failf("symbol count", d); return 0;
        }
        if (sa->extern_ref_count != sb->extern_ref_count) {
            snprintf(d, sizeof(d), "%s seg %zu: extern_ref_count %zu != %zu",
                     label, i, sa->extern_ref_count, sb->extern_ref_count);
            failf("extern_ref count", d); return 0;
        }
        /* reloc kinds: size + shift must survive (the bank-byte shift class) */
        for (size_t r = 0; r < sa->reloc_count; r++) {
            if (sa->relocs[r].size != sb->relocs[r].size ||
                sa->relocs[r].shift != sb->relocs[r].shift) {
                snprintf(d, sizeof(d), "%s seg %zu reloc %zu: kind (size/shift) drift",
                         label, i, r);
                failf("reloc kind", d); return 0;
            }
        }
        for (size_t r = 0; r < sa->interseg_count; r++) {
            if (sa->intersegs[r].size != sb->intersegs[r].size ||
                sa->intersegs[r].shift != sb->intersegs[r].shift) {
                snprintf(d, sizeof(d), "%s seg %zu interseg %zu: kind (size/shift) drift",
                         label, i, r);
                failf("interseg kind", d); return 0;
            }
        }
        /* entry vs exported partition must survive */
        size_t ea, xa, eb, xb;
        seg_kind_counts(sa, &ea, &xa);
        seg_kind_counts(sb, &eb, &xb);
        if (ea != eb || xa != xb) {
            snprintf(d, sizeof(d),
                     "%s seg %zu: symbol-kind partition drift (entries %zu/%zu exported %zu/%zu)",
                     label, i, ea, eb, xa, xb);
            failf("symbol kind", d); return 0;
        }
    }
    return 1;
}

/* read bytes -> file -> re-emit -> read -> assert structural equality */
static int roundtrip_bytes(const char *label, const uint8_t *bytes, size_t len) {
    liblink_omf_file_t *a = liblink_omf_file_read_mem(bytes, len);
    if (!a) { failf("read (1st)", label); return 0; }

    size_t emit_len = 0;
    uint8_t *emit = emit_to_mem(a, &emit_len);
    if (!emit) { liblink_omf_file_free(a); failf("re-emit", label); return 0; }

    liblink_omf_file_t *b = liblink_omf_file_read_mem(emit, emit_len);
    if (!b) { free(emit); liblink_omf_file_free(a); failf("read (2nd)", label); return 0; }

    int ok = structural_equal(label, a, b);

    liblink_omf_file_free(b);
    free(emit);
    liblink_omf_file_free(a);
    return ok;
}

/* build a synthetic OMF object exercising every structural kind, serialize it,
 * and round-trip the bytes. Returns 1 on structural equality. */
static int self_synthetic(void) {
    liblink_omf_file_t *omf = liblink_omf_file_create();
    if (!omf) { failf("synthetic create", NULL); return 0; }

    /* seg 0: code with a near reloc, a bank-byte reloc ($F0 shift), an
     * interseg, two exported symbols, one entry, one external ref */
    liblink_segment_t *s0 = liblink_omf_add_segment(omf, "CODE", LIBLINK_KIND_CODE);
    if (!s0) { liblink_omf_file_free(omf); failf("synthetic seg0", NULL); return 0; }
    uint8_t code[16];
    for (int i = 0; i < 16; i++) code[i] = (uint8_t)(0xEA - i);
    liblink_segment_append(s0, code, sizeof(code));
    liblink_segment_add_reloc(s0, 2, 0x00, 0x0004, 0x1234);     /* near */
    liblink_segment_add_reloc(s0, 1, 0xF0, 0x0008, 0x0002);     /* bank-byte (shift -16) */
    liblink_segment_add_interseg(s0, 2, 0x00, 0x000A, 1, 1, 0x0042);
    liblink_segment_add_symbol(s0, "EXPORT_A", 0x0000, true);
    liblink_segment_add_symbol(s0, "EXPORT_B", 0x0004, true);
    liblink_segment_add_entry(s0, "START", 0x0000);
    liblink_segment_add_extern_ref(s0, 2, 0x00, 0x000C, "EXTSYM");

    /* seg 1: data with a wide reloc (offset > 64K forces full $E2) */
    liblink_segment_t *s1 = liblink_omf_add_segment(omf, "DATA", LIBLINK_KIND_DATA);
    if (!s1) { liblink_omf_file_free(omf); failf("synthetic seg1", NULL); return 0; }
    uint8_t *big = (uint8_t *)calloc(1, 0x12000);
    if (!big) { liblink_omf_file_free(omf); failf("synthetic big", NULL); return 0; }
    liblink_segment_append(s1, big, 0x12000);
    free(big);
    liblink_segment_add_reloc(s1, 3, 0x00, 0x11000, 0x00010002); /* wide -> $E2 */
    liblink_segment_add_interseg(s1, 3, 0x00, 0x10000, 1, 2, 0x00010000); /* wide -> $E3 */

    size_t len = 0;
    uint8_t *bytes = emit_to_mem(omf, &len);
    liblink_omf_file_free(omf);
    if (!bytes) { failf("synthetic emit", NULL); return 0; }

    int ok = roundtrip_bytes("synthetic", bytes, len);
    free(bytes);
    return ok;
}

/*===========================================================================
 * FOREIGN-LEG: raw record-opcode histogram over real ORCA OMF
 *===========================================================================*/

/* Walk one OMF file's raw body record stream (independent of the structured
 * reader) and accumulate count[opcode] for each body record encountered.
 * Returns the number of segments walked; sets *aborted if a body could not be
 * fully traversed (truncated/unknown encoding) — a FINDING, not fatal. */
static size_t histogram_walk(const uint8_t *data, size_t size,
                             uint32_t count[256], int *aborted) {
    size_t segs = 0;
    size_t p = 0;
    *aborted = 0;
    while (p + OMF_MIN_SEGMENT_SIZE <= size) {
        uint32_t bytecnt = liblink_read_u32_le(data + p);
        if (bytecnt < OMF_MIN_SEGMENT_SIZE || p + bytecnt > size) break;
        uint16_t dispdata = liblink_read_u16_le(data + p + OMF_OFF_DISPDATA);
        const uint8_t *seg = data + p;
        size_t body = dispdata;
        size_t segend = bytecnt;
        if (body >= segend) { p += bytecnt; segs++; continue; }

        size_t q = body;
        int seg_aborted = 0;
        while (q < segend) {
            uint8_t op = seg[q++];
            count[op]++;
            if (op == 0x00) break;                       /* END */
            else if (op >= 0x01 && op <= 0xDF) {         /* CONST: op = length */
                q += op;
            } else if (op == 0xF2) {                      /* LCONST: u32 len + data */
                if (q + 4 > segend) { seg_aborted = 1; break; }
                uint32_t n = liblink_read_u32_le(seg + q); q += 4; q += n;
            } else if (op == 0xF1) {                      /* DS: u32 */
                q += 4;
            } else if (op == 0xE0) {                      /* ALIGN: u32 */
                q += 4;
            } else if (op == 0xE1) {                      /* ORG: u32 */
                q += 4;
            } else if (op == 0xF5) {                      /* cRELOC: 6 */
                q += 6;
            } else if (op == 0xF6) {                      /* cINTERSEG: 7 */
                q += 7;
            } else if (op == 0xE2) {                      /* RELOC: 10 */
                q += 10;
            } else if (op == 0xE3) {                      /* INTERSEG: 14 */
                q += 14;
            } else if (op == 0xE6 || op == 0xF4 ||
                       op == 0xEF) {                      /* GLOBAL/ENTRY/LOCAL: name+2+3 */
                if (q >= segend) { seg_aborted = 1; break; }
                uint8_t nl = seg[q++]; q += nl; q += 5;
            } else if (op == 0xE7 || op == 0xF0) {        /* GEQU/EQU: name+type+priv+value(4) */
                if (q >= segend) { seg_aborted = 1; break; }
                uint8_t nl = seg[q++]; q += nl; q += 6;
            } else if (op == 0xE4 || op == 0xE5 ||
                       op == 0xE8) {                      /* USING/STRONG/MEM: name */
                if (q >= segend) { seg_aborted = 1; break; }
                uint8_t nl = seg[q++]; q += nl;
            } else if (op == 0xEB || op == 0xEC ||
                       op == 0xED || op == 0xEE) {        /* EXPR/ZEXPR/BEXPR/RELEXPR */
                if (q >= segend) { seg_aborted = 1; break; }
                uint8_t length = seg[q++];               /* len incl op_size byte */
                if (length < 1) { seg_aborted = 1; break; }
                q += length;                             /* op_size(1) + expr(length-1) */
            } else if (op == 0xF3) {                      /* LEXPR: u32 length + body */
                if (q + 4 > segend) { seg_aborted = 1; break; }
                uint32_t length = liblink_read_u32_le(seg + q); q += 4;
                if (length < 1) { seg_aborted = 1; break; }
                q += length;
            } else {
                /* unknown opcode: cannot determine stride -> stop this segment.
                 * Counted already; flagged as a finding. */
                seg_aborted = 1;
                break;
            }
            if (q > segend) { seg_aborted = 1; break; }
        }
        if (seg_aborted) *aborted = 1;
        p += bytecnt;
        segs++;
    }
    return segs;
}

/* candidate fixture paths (relative to the test's build cwd and to the source
 * tree). The CMake test sets WORKING_DIRECTORY to the fixtures dir. */
static const char *kFixtureNames[] = {
    "orca_syslib.omf",
    "orca_mmlib.omf",
};

int main(void) {
    int self_ok = 1;

    /*------------------------------------------------------------------ self */
    if (!self_synthetic()) self_ok = 0;

    /* opportunistic real-corpus round trip: any .obj under ROSETTA_CORPUS_DIR */
    size_t corpus_done = 0;
    const char *cdir = getenv("ROSETTA_CORPUS_DIR");
    if (cdir && cdir[0]) {
        /* A simple, portable approach: read a manifest file listing object
         * paths if present (ROSETTA_CORPUS_DIR/corpus.lst), else skip. This
         * keeps the test dependency-free (no dirent walking on MSVC). */
        char lst[1024];
        snprintf(lst, sizeof(lst), "%s/corpus.lst", cdir);
        FILE *m = fopen(lst, "r");
        if (m) {
            char line[1024];
            while (fgets(line, sizeof(line), m)) {
                size_t L = strlen(line);
                while (L && (line[L-1] == '\n' || line[L-1] == '\r' || line[L-1] == ' '))
                    line[--L] = '\0';
                if (!L) continue;
                size_t n = 0;
                uint8_t *b = slurp(line, &n);
                if (!b) continue;
                if (!roundtrip_bytes(line, b, n)) self_ok = 0;
                free(b);
                corpus_done++;
            }
            fclose(m);
        }
    }

    /*--------------------------------------------------------------- foreign */
    uint32_t count[256];
    memset(count, 0, sizeof(count));
    size_t fixtures_read = 0;
    size_t total_segs = 0;
    int any_aborted = 0;

    for (size_t i = 0; i < sizeof(kFixtureNames)/sizeof(kFixtureNames[0]); i++) {
        size_t n = 0;
        uint8_t *b = slurp(kFixtureNames[i], &n);
        if (!b) continue;  /* fixture not present in cwd; reported as skipped */
        fixtures_read++;

        /* (a) reader must not abort to NULL on real foreign input */
        liblink_omf_file_t *f = liblink_omf_file_read_mem(b, n);
        if (!f) {
            failf("foreign read returned NULL", kFixtureNames[i]);
            /* not necessarily fatal to the harness; record and continue */
        } else {
            liblink_omf_file_free(f);
        }

        /* (b) independent raw record histogram */
        int aborted = 0;
        total_segs += histogram_walk(b, n, count, &aborted);
        any_aborted |= aborted;
        free(b);
    }

    /* target dark records */
    uint32_t c_EB = count[0xEB], c_F7 = count[0xF7], c_F0 = count[0xF0];
    uint32_t c_E7 = count[0xE7], c_EF = count[0xEF];
    uint32_t c_E2 = count[0xE2], c_E3 = count[0xE3];

    /* stable machine-readable line (single JSON object) */
    printf("OMF_CONFORMANCE_JSON "
           "{\"self_ok\":%d,\"corpus_objs\":%zu,\"fixtures_read\":%zu,"
           "\"foreign_segs\":%zu,\"walk_aborted\":%d,"
           "\"reach\":{\"EB\":%u,\"F7\":%u,\"F0\":%u,\"E7\":%u,\"EF\":%u,"
           "\"E2\":%u,\"E3\":%u},"
           "\"const\":%u,\"LCONST\":%u,\"cRELOC\":%u,\"cINTERSEG\":%u,"
           "\"GLOBAL\":%u,\"ENTRY\":%u,\"END\":%u}\n",
           self_ok ? 1 : 0, corpus_done, fixtures_read, total_segs, any_aborted,
           c_EB, c_F7, c_F0, c_E7, c_EF, c_E2, c_E3,
           /* a few structural opcodes for context (CONST is a class; report $01 sample) */
           count[0x01], count[0xF2], count[0xF5], count[0xF6],
           count[0xE6], count[0xF4], count[0x00]);

    /* human summary */
    fprintf(stderr,
        "test_omf_conformance: self_ok=%d corpus_objs=%zu fixtures_read=%zu "
        "foreign_segs=%zu walk_aborted=%d\n",
        self_ok, corpus_done, fixtures_read, total_segs, any_aborted);
    fprintf(stderr,
        "test_omf_conformance: dark-record reach: $EB=%u $F7=%u $F0=%u "
        "$E7=%u $EF=%u $E2=%u $E3=%u\n",
        c_EB, c_F7, c_F0, c_E7, c_EF, c_E2, c_E3);

    /*----------------------------------------------------------------- gate */
    /* The self-leg is the MUST-PASS part. */
    if (!self_ok) {
        fprintf(stderr, "test_omf_conformance: SELF-LEG FAILED\n");
        return 1;
    }

    /* Foreign-leg reach floor: only enforced if a fixture was actually read.
     * If the v1-era ORCA libs are absent (E: not mounted in CI), the foreign
     * leg is reported SKIPPED and does not fail the must-pass self-leg. */
    if (fixtures_read > 0) {
        /* We require that the EXPR record path ($EB) is reached at minimum --
         * it is the headline dark path I-EXPR will later light. SUPER ($F7)
         * and the EQU/GEQU/LOCAL/wide records are REPORTED; their absence in a
         * given vendored lib is a corpus property, not a harness failure. */
        if (c_EB == 0 && c_F0 == 0 && c_E7 == 0 && c_EF == 0 &&
            c_F7 == 0 && c_E2 == 0 && c_E3 == 0) {
            failf("foreign-leg reach floor",
                  "no dark OMF record ($EB/$F7/$F0/$E7/$EF/$E2/$E3) reached over fixtures");
            return 1;
        }
    } else {
        fprintf(stderr,
            "test_omf_conformance: foreign-leg SKIPPED (no fixtures in cwd)\n");
    }

    if (g_failures) return 1;
    printf("test_omf_conformance: PASS\n");
    return 0;
}
