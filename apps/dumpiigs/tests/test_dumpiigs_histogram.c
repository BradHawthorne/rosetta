/**
 * @file test_dumpiigs_histogram.c
 * @brief I-DUMPOBJ ctest — blessed record-histogram baseline.
 *
 * Registered OUTSIDE the asmiigs|liblink|linkiigs regex group (its name is
 * "dumpiigs_histogram") so the 35/35 count is preserved.
 *
 * Two legs, both READ-ONLY (the dumper emits no objects):
 *
 *  SYNTHETIC leg (must-pass, self-contained): build an in-memory OMF segment
 *  carrying one of (nearly) every record opcode — CONST, LCONST, cRELOC,
 *  cINTERSEG, RELOC, INTERSEG, GLOBAL, ENTRY, LOCAL, GEQU, EQU, USING, STRONG,
 *  MEM, ALIGN, ORG, DS, the EXPR ($EB) postfix form, and a SUPER ($F7) page
 *  list — dump it in histogram mode, and assert the {opcode->count} histogram
 *  exactly matches the blessed baseline AND that the dump did not abort. This
 *  proves the record walk strides every record type AND that EXPR-tree + SUPER
 *  page-walk decode is reached.
 *
 *  FOREIGN leg (demonstration + reach assertion): dump the 2 vendored real ORCA
 *  library fixtures (argv[1] = their dir) in histogram mode and assert the
 *  per-file histogram matches the blessed baseline captured from genuine ORCA
 *  objects (so a decode regression on real third-party OMF is caught).
 *
 * Run with env DUMPIIGS_BLESS=1 to PRINT the live histograms instead of
 * asserting — used once to capture/refresh the blessed baselines below.
 */

#include "dumpiigs.h"
#include "liblink.h"   /* OMF write helpers via the public read-helpers + format */
#include "omf_format.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
static void failf(const char *w, const char *d) {
    fprintf(stderr, "test_dumpiigs_histogram: FAIL: %s%s%s\n",
            w, d ? " - " : "", d ? d : "");
    g_fail++;
}

/*===========================================================================
 * Capture a dump into an in-memory buffer (so we can compare the histogram
 * line without touching the filesystem).
 *===========================================================================*/

static char *dump_to_string(const uint8_t *data, size_t size, const char *label,
                            dumpiigs_mode_t mode, int *aborted_out) {
    /* Portable (no open_memstream): dump to a tmpfile, read it back. */
    FILE *fp = tmpfile();
    if (!fp) return NULL;
    int ab = dumpiigs_dump_mem(label, data, size, mode, fp);
    if (aborted_out) *aborted_out = ab;
    fflush(fp);
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    buf[got] = '\0';
    fclose(fp);
    return buf;  /* caller frees */
}

/* Extract the "hist":{...} object substring from a histogram-mode line. */
static const char *hist_of(const char *line) {
    const char *h = strstr(line, "\"hist\":");
    return h ? h + 7 : NULL;  /* points at the '{' */
}

static int hist_equals(const char *line, const char *expect_hist) {
    const char *h = hist_of(line);
    if (!h) return 0;
    /* compare up to the closing brace of the hist object (single-level: no
     * nested braces inside a histogram object) */
    const char *end = strchr(h, '}');
    if (!end) return 0;
    size_t n = (size_t)(end - h) + 1;
    return strlen(expect_hist) == n && strncmp(h, expect_hist, n) == 0;
}

/*===========================================================================
 * Little-endian writers for building the synthetic OMF image.
 *===========================================================================*/

static void w16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void w24(uint8_t *p, uint32_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); }
static void w32(uint8_t *p, uint32_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }

/*===========================================================================
 * Build a synthetic single-segment OMF v2.1 image covering many record types.
 * Returns malloc'd bytes; *out_size set.
 *===========================================================================*/

static uint8_t *build_synth(size_t *out_size) {
    /* body record bytes (after the 0-length SEGNAME), opcode-first each */
    uint8_t body[512];
    size_t b = 0;

    /* CONST (len=3) + 3 data */
    body[b++] = 0x03; body[b++]=0xAA; body[b++]=0xBB; body[b++]=0xCC;
    /* LCONST u32 len=2 + data */
    body[b++] = 0xF2; w32(body+b,2); b+=4; body[b++]=0x11; body[b++]=0x22;
    /* ALIGN u32 */
    body[b++] = 0xE0; w32(body+b,0x100); b+=4;
    /* ORG u32 */
    body[b++] = 0xE1; w32(body+b,0); b+=4;
    /* DS u32 */
    body[b++] = 0xF1; w32(body+b,4); b+=4;
    /* MEM u32.  Ledger L65-02: this fixture wrote MEM as a length-prefixed
     * NAME, because dump.c read it as one.  `omf_records.c` enc_mem writes
     * `opcode + u32` and omf.c reads that.  A fixture built from the reader
     * can only ever ratify the reader -- the fourth instance of that pattern
     * this audit has turned up. */
    body[b++] = 0xE8; w32(body+b,0x40); b+=4;
    /* USING (name) */
    body[b++] = 0xE4; body[b++]=4; memcpy(body+b,"USNG",4); b+=4;
    /* STRONG (name) */
    body[b++] = 0xE5; body[b++]=4; memcpy(body+b,"STRG",4); b+=4;
    /* cRELOC size shift off(2) val(2) */
    body[b++] = 0xF5; body[b++]=2; body[b++]=0; w16(body+b,0x10); b+=2; w16(body+b,0x40); b+=2;
    /* cINTERSEG size shift off(2) seg(1) segoff(2) */
    body[b++] = 0xF6; body[b++]=3; body[b++]=0; w16(body+b,0x20); b+=2; body[b++]=2; w16(body+b,0x80); b+=2;
    /* RELOC size shift off(4) val(4) */
    body[b++] = 0xE2; body[b++]=3; body[b++]=0; w32(body+b,0x1000); b+=4; w32(body+b,0x4000); b+=4;
    /* INTERSEG size shift off(4) file(2) seg(2) target(4) */
    body[b++] = 0xE3; body[b++]=3; body[b++]=0; w32(body+b,0x2000); b+=4; w16(body+b,1); b+=2; w16(body+b,2); b+=2; w32(body+b,0x8000); b+=4;
    /* GLOBAL name + type+priv + val(3) */
    body[b++] = 0xE6; body[b++]=4; memcpy(body+b,"GLOB",4); b+=4; body[b++]='N'; body[b++]=0; w24(body+b,0x1234); b+=3;
    /* ENTRY name + type+priv + val(3) */
    body[b++] = 0xF4; body[b++]=4; memcpy(body+b,"ENTR",4); b+=4; body[b++]='N'; body[b++]=0; w24(body+b,0x5678); b+=3;
    /* LOCAL name + type+priv + val(3) */
    body[b++] = 0xEF; body[b++]=4; memcpy(body+b,"LOCL",4); b+=4; body[b++]='N'; body[b++]=0; w24(body+b,0x9ABC); b+=3;
    /* GEQU / EQU: namelen name lenattr(2) type(1) priv(1) EXPRESSION.
     * Ledger L65-02.  This fixture used to write `type priv value(4)` -- the
     * layout dump.c and liblink.c READ -- which is four bytes shorter than what
     * `omf_records.c` enc_equ_at actually WRITES.  The value lives in an
     * expression (`$81 <u32> $00`), not in a fixed field. */
    body[b++] = 0xE7; body[b++]=4; memcpy(body+b,"GEQU",4); b+=4;
    w16(body+b,2); b+=2; body[b++]='N'; body[b++]=0;
    body[b++]=0x81; w32(body+b,0xDEAD); b+=4; body[b++]=0x00;
    body[b++] = 0xF0; body[b++]=3; memcpy(body+b,"EQU",3); b+=3;
    w16(body+b,2); b+=2; body[b++]='N'; body[b++]=0;
    body[b++]=0x81; w32(body+b,0xBEEF); b+=4; body[b++]=0x00;
    /* EXPR $EB: length(incl op_size) + op_size + postfix(PushAbs i4, PushLabel "X", Add, End) */
    {
        uint8_t expr[64]; size_t e = 0;
        /* Ledger DMP-01: this wrote `$80` WITH a 4-byte operand, matching the
         * dumper's old table.  $80 is PCounter and takes none; $81 is the
         * 4-byte Value.  Emit both, so the fixture exercises the pair that
         * used to be confused for each other. */
        expr[e++] = 0x80;                                /* PCounter */
        expr[e++] = 0x81; w32(expr+e, 0x42); e += 4;     /* Value $42 */
        expr[e++] = 0x83; expr[e++] = 1; expr[e++] = 'X'; /* PushLabel "X" */
        expr[e++] = 0x01;                                 /* Add */
        expr[e++] = 0x00;                                 /* End */
        /* Ledger L65-01, and this is the re-bless the header comment below
         * predicted.  SPEC framing: `$EB numbytes <expr> $00`, where numbytes
         * is the count of bytes to PATCH and the record ends at the
         * expression's own terminator -- no record-length and no op_size byte.
         * Built the house way, this fixture desynchronised the corrected
         * reader by exactly one byte and the histogram grew a phantom `83`. */
        body[b++] = 0xEB;
        body[b++] = 2;                  /* numbytes: bytes to patch */
        memcpy(body + b, expr, e); b += e;
    }
    /* SUPER $F7: u32 len + type + page-list. type=0 (RELOC2). list: count=2 offs 0x10,0x20 ; then page-skip 0x81 (+1) ; count=1 off 0x05 */
    {
        uint8_t s[32]; size_t k = 0;
        s[k++] = 0x00;            /* super_type RELOC2 */
        s[k++] = 0x02; s[k++]=0x10; s[k++]=0x20;  /* page0: 2 patches */
        s[k++] = 0x81;            /* skip 1 page (page now 1 via the +1) */
        s[k++] = 0x01; s[k++]=0x05;               /* 1 patch */
        body[b++] = 0xF7;
        w32(body + b, (uint32_t)k); b += 4;
        memcpy(body + b, s, k); b += k;
    }
    /* END */
    body[b++] = 0x00;

    /* Header (44) + LOADNAME(10) + SEGNAME len(1, =0) + body */
    size_t dispname = OMF_FIXED_HEADER_SIZE;          /* 0x2C */
    size_t segname_lenpos = dispname + OMF_LOADNAME_LEN;
    size_t dispdata = segname_lenpos + 1;             /* body starts after the 0-len SEGNAME */
    size_t total = dispdata + b;

    uint8_t *img = calloc(1, total);
    if (!img) return NULL;
    w32(img + OMF_OFF_BYTECNT, (uint32_t)total);
    img[OMF_OFF_LABLEN]  = 0;     /* numeric local-label form: Pascal SEGNAME */
    img[OMF_OFF_NUMLEN]  = 4;
    img[OMF_OFF_VERSION] = 2;
    w32(img + OMF_OFF_BANKSIZE, 0x10000);
    w16(img + OMF_OFF_DISPNAME, (uint16_t)dispname);
    w16(img + OMF_OFF_DISPDATA, (uint16_t)dispdata);
    /* LOADNAME left as 10 spaces? zeros are fine for the dumper; set spaces. */
    memset(img + dispname, ' ', OMF_LOADNAME_LEN);
    img[segname_lenpos] = 0;      /* SEGNAME length 0 */
    memcpy(img + dispdata, body, b);

    *out_size = total;
    return img;
}

/*===========================================================================
 * BLESSED baselines (the "hist":{...} object, verbatim).
 *===========================================================================*/

/* Synthetic: one of each opcode listed above; SUPER/EXPR appear once. */
static const char *kSynthHist =
    "{\"00\":1,\"03\":1,\"E0\":1,\"E1\":1,\"E2\":1,\"E3\":1,\"E4\":1,\"E5\":1,"
    "\"E6\":1,\"E7\":1,\"E8\":1,\"EB\":1,\"EF\":1,\"F0\":1,\"F1\":1,\"F2\":1,"
    "\"F4\":1,\"F5\":1,\"F6\":1,\"F7\":1}";

/* Foreign fixtures: captured from the genuine ORCA libraries (see DUMPIIGS_BLESS).
 *
 * NOTE — the diagnosis below is WRONG, and the correction matters because it
 * changes what needs fixing. Kept in place so the reasoning can be followed.
 *
 * The original note attributed the mis-parse to "v1-era" EXPR framing, and
 * concluded that honouring v1 framing would fix it. The 2026-08-28 audit
 * reproduced the identical mis-parse on a VERSION=2 header (op_size=131), so the
 * defect is VERSION-INDEPENDENT: all three readers parse `$EB len op_size <expr>`
 * while the wire format is `$EB numbytes <expr>`. The observation that "op_size
 * $83/$87 is the FIRST EXPR-body byte, not a record op_size" is exactly what that
 * off-by-one-field produces — the observation was right, the explanation was not.
 * Ledger L65-01.
 *
 * A second, sharper problem with this file: DUMP_MODE_HISTOGRAM never calls
 * expr_walk (dump.c:365-374, 383-392), so a baseline blessed in histogram mode
 * STRUCTURALLY CANNOT catch an EXPR regression. The same crt0.omf reports
 * aborted=true rc=1 in text and JSON mode and aborted=false rc=0 under
 * --histogram, and the synthetic leg below asserts !ab in histogram mode. So the
 * baselines are not merely blessing wrong output — they are blessing output from
 * a mode that cannot observe the thing they are supposed to guard. Ledger TST-07.
 *
 * What remains true: the histogram is deterministic for the same input bytes, so
 * it does catch a stride change on real third-party ORCA OMF. That is worth
 * keeping. The re-bless discipline is also right — when the framing is corrected
 * these baselines get re-blessed, aborted flips false, and the post-EXPR opcode
 * tail shifts. The correction needed is to walk expressions in histogram mode (or
 * assert the abort flag from a mode that does), so that a future re-bless is
 * evidence of a deliberate change rather than of nothing. */
static const char *kSyslibHist =
    "{\"00\":28,\"01\":5,\"02\":4,\"03\":1,\"04\":2,\"06\":2,\"07\":1,\"08\":5,"
    "\"09\":3,\"0B\":1,\"0E\":1,\"12\":1,\"14\":1,\"15\":1,\"18\":1,\"1A\":1,"
    "\"1B\":1,\"1C\":1,\"1D\":1,\"1E\":1,\"1F\":1,\"26\":1,\"29\":3,\"2A\":2,"
    "\"2D\":1,\"33\":1,\"37\":1,\"39\":1,\"41\":1,\"4C\":1,\"5F\":1,\"61\":1,"
    "\"63\":1,\"6A\":1,\"7E\":8,\"85\":1,\"88\":1,\"C6\":1,\"E4\":14,\"EB\":18,"
    "\"ED\":1,\"F0\":1,\"F2\":3,\"F3\":14}";
static const char *kMmlibHist =
    "{\"00\":4,\"01\":2,\"02\":1,\"05\":1,\"07\":1,\"0B\":1,\"0C\":2,\"0E\":1,"
    "\"10\":1,\"11\":2,\"16\":1,\"19\":1,\"1B\":1,\"1D\":1,\"2A\":1,\"42\":2,"
    "\"4B\":1,\"55\":1,\"63\":1,\"6D\":1,\"72\":1,\"7E\":2,\"B7\":1,\"E4\":8,"
    "\"E6\":2,\"E7\":1,\"EB\":4,\"ED\":3,\"F2\":3,\"F3\":6}";

struct foreign_fixture { const char *name; const char **expect; };

int main(int argc, char **argv) {
    int bless = (getenv("DUMPIIGS_BLESS") != NULL);

    /*---------------------------------------------------------------- SYNTH */
    {
        size_t n = 0;
        uint8_t *img = build_synth(&n);
        if (!img) { failf("build_synth", "alloc"); return 1; }
        int ab = 0;
        char *line = dump_to_string(img, n, "synth", DUMP_MODE_HISTOGRAM, &ab);
        if (!line) { failf("dump synth", NULL); free(img); return 1; }
        if (bless) {
            printf("SYNTH %s", line);
        } else {
            if (ab) failf("synth aborted (record stride failed)", line);
            if (!hist_equals(line, kSynthHist))
                failf("synth histogram mismatch", line);
        }
        /* Also exercise the JSON + TEXT paths so a crash there is caught. */
        char *js = dump_to_string(img, n, "synth", DUMP_MODE_JSON, NULL);
        char *tx = dump_to_string(img, n, "synth", DUMP_MODE_TEXT, NULL);
        if (!js || !strstr(js, "\"PushLabel\"")) failf("json EXPR tree missing PushLabel", js);
        if (!js || !strstr(js, "\"super_type\"")) failf("json SUPER walk missing super_type", js);
        if (!tx || !strstr(tx, "EXPR")) failf("text dump missing EXPR", NULL);
        free(js); free(tx);
        free(line); free(img);
    }

    /*-------------------------------------------------------------- FOREIGN */
    if (argc > 1) {
        struct foreign_fixture fx[] = {
            { "orca_syslib.omf", &kSyslibHist },
            { "orca_mmlib.omf",  &kMmlibHist },
        };
        for (size_t i = 0; i < sizeof(fx)/sizeof(fx[0]); i++) {
            char path[1024];
            snprintf(path, sizeof(path), "%s/%s", argv[1], fx[i].name);
            FILE *fp = fopen(path, "rb");
            if (!fp) {
                fprintf(stderr, "test_dumpiigs_histogram: NOTE: fixture %s absent — skipped\n", path);
                continue;
            }
            fseek(fp, 0, SEEK_END); long sz = ftell(fp); fseek(fp, 0, SEEK_SET);
            uint8_t *buf = malloc(sz > 0 ? (size_t)sz : 1);
            size_t got = buf ? fread(buf, 1, (size_t)sz, fp) : 0;
            fclose(fp);
            if (!buf) { failf("fixture alloc", fx[i].name); continue; }
            int ab = 0;
            char *line = dump_to_string(buf, got, fx[i].name, DUMP_MODE_HISTOGRAM, &ab);
            if (!line) { failf("dump fixture", fx[i].name); free(buf); continue; }
            if (bless) {
                printf("%s %s", fx[i].name, line);
            } else if (*fx[i].expect) {
                if (!hist_equals(line, *fx[i].expect))
                    failf(fx[i].name, line);
            } else {
                /* baseline not yet blessed: just require a non-empty decode and
                 * report — demonstrates record-level decode of real ORCA OMF. */
                if (!hist_of(line)) failf("fixture produced no histogram", fx[i].name);
                fprintf(stderr, "test_dumpiigs_histogram: foreign %s decoded: %s",
                        fx[i].name, line);
            }
            free(line); free(buf);
        }
    } else {
        fprintf(stderr, "test_dumpiigs_histogram: NOTE: no fixture dir argv[1] — foreign leg skipped\n");
    }

    if (g_fail) {
        fprintf(stderr, "test_dumpiigs_histogram: %d failure(s)\n", g_fail);
        return 1;
    }
    printf("test_dumpiigs_histogram: PASS\n");
    return 0;
}
