/**
 * @file test_ingest.c
 * @brief E-INGEST unit test — per-quirk toggle table fail-loud + read-only
 *        dialect auto-detect resolver + manifest JSON correctness.
 *
 * Master-plan item E-INGEST (m0/ROSETTA_MASTER_PLAN.md). Registered OUTSIDE the
 * `asmiigs|liblink|linkiigs` ctest regex group (test name `test_ingest`) so the
 * 35/35 golden count is preserved (mirrors test_omf_records #31).
 *
 * This test is self-contained: it writes tiny synthetic source files to the
 * temp area to drive the marker scan, then deletes them. It asserts:
 *   (1) the cc65-style FindFeature fail-loud on an unknown quirk key;
 *   (2) the MPW default of the whole quirk block (the byte-identity floor);
 *   (3) a strongly-MPW file resolves AUTO-MPW (the owned-corpus posture);
 *   (4) a strongly-ORCA file with NO collision token resolves AUTO-ORCA;
 *   (5) a strongly-ORCA file WITH a collision token stays MPW + arms FAIL-LOUD
 *       (the pain-6 "collisions FAIL-LOUD not silent" contract);
 *   (6) --dialect-orca master override pins ORCA regardless of markers;
 *   (7) the manifest JSON carries the resolved dialect + how-resolved + the
 *       marker evidence + the disposition histogram.
 */
#include "ingest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
#define CHECK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", (msg)); g_fail++; } \
    else { fprintf(stderr, "ok: %s\n", (msg)); } \
} while (0)

/* Write `content` to a fresh temp file, return its path (static buffer). */
static const char *write_temp(const char *tag, const char *content) {
    static char path[512];
    const char *tmp = getenv("TEMP");
    if (!tmp) tmp = getenv("TMP");
    if (!tmp) tmp = ".";
    snprintf(path, sizeof(path), "%s/_ingest_test_%s.s", tmp, tag);
    FILE *fp = fopen(path, "wb");
    if (!fp) return NULL;
    fputs(content, fp);
    fclose(fp);
    return path;
}

int main(void) {
    /* ---- (1) FindFeature fail-loud + quirk table integrity ---- */
    CHECK(ingest_quirk_find("pipe_is_shift") == QUIRK_PIPE_IS_SHIFT,
          "find pipe_is_shift");
    CHECK(ingest_quirk_find("geu_auto_export") == QUIRK_GEU_AUTO_EXPORT,
          "find geu_auto_export");
    CHECK(ingest_quirk_find("PIPE_IS_SHIFT") == QUIRK_PIPE_IS_SHIFT,
          "find is case-insensitive");
    CHECK(ingest_quirk_find("no_such_quirk") == QUIRK_UNKNOWN,
          "unknown quirk -> QUIRK_UNKNOWN (fail-loud sentinel)");
    CHECK(ingest_quirk_find(NULL) == QUIRK_UNKNOWN, "NULL key -> QUIRK_UNKNOWN");

    ingest_quirks_t q;
    bool err = false;
    ingest_quirks_init_mpw(&q);
    /* ---- (2) MPW default of the whole block (byte-identity floor) ---- */
    for (int i = 0; i < QUIRK__COUNT; i++) {
        CHECK(q.on[i] == ingest_quirk_table[i].mpw_default,
              "quirk default == MPW value");
    }
    CHECK(ingest_quirk_set(&q, "pipe_is_shift", true, &err) && !err,
          "set known quirk succeeds");
    CHECK(!ingest_quirk_set(&q, "bogus", true, &err) && err,
          "set unknown quirk fails loud (err_unknown=true)");

    /* ---- (3) strongly-MPW file -> AUTO-MPW ---- */
    {
        const char *p = write_temp("mpw",
            "* MPW-flavored module\n"
            "boot_code PROC temporg $000800\n"
            "          ENTRY  start_here\n"
            "          mcopy  port.macros\n"
            "          IF     foo\n"
            "          ELSEIF bar\n"
            "          ENDIF\n");
        CHECK(p != NULL, "temp mpw file written");
        ingest_scan_t s; bool orca = true;
        CHECK(ingest_scan_file(p, &s), "scan mpw file");
        ingest_resolve_t r = ingest_resolve(&s, false, &orca);
        CHECK(r == INGEST_RESOLVE_AUTO_MPW, "mpw markers -> AUTO-MPW");
        CHECK(orca == false, "mpw file resolves dialect MPW");
        CHECK(s.mpw_score > s.orca_score, "mpw_score dominates");
        remove(p);
    }

    /* ---- (4) strongly-ORCA file, no collision -> AUTO-ORCA ---- */
    {
        const char *p = write_temp("orca",
            "* ORCA-flavored module\n"
            "          keep   myobj\n"
            "MyConst   gequ   $1234\n"
            "          start  seg1\n"
            "          aif    &foo,.lbl\n"
            ".lbl      ago    .done\n"
            ".done     anop\n");
        CHECK(p != NULL, "temp orca file written");
        ingest_scan_t s; bool orca = false;
        CHECK(ingest_scan_file(p, &s), "scan orca file");
        CHECK(s.orca_score > s.mpw_score, "orca_score dominates");
        CHECK(s.collision_tokens == 0, "no collision tokens in clean orca file");
        ingest_resolve_t r = ingest_resolve(&s, false, &orca);
        CHECK(r == INGEST_RESOLVE_AUTO_ORCA, "orca markers -> AUTO-ORCA");
        CHECK(orca == true, "clean orca file resolves dialect ORCA");
        remove(p);
    }

    /* ---- (5) strongly-ORCA WITH collision -> stays MPW + FAIL-LOUD ---- */
    {
        const char *p = write_temp("collide",
            "* ORCA markers but ambiguous | operator present\n"
            "          keep   myobj\n"
            "MyConst   gequ   $1234\n"
            "          aif    .foo\n"
            "Val       equ    A|B\n");   /* `|` = the collision token */
        CHECK(p != NULL, "temp collision file written");
        ingest_scan_t s; bool orca = true;
        CHECK(ingest_scan_file(p, &s), "scan collision file");
        CHECK(s.orca_score > s.mpw_score, "orca markers still dominate");
        CHECK(s.collision_tokens > 0, "collision token detected");
        ingest_resolve_t r = ingest_resolve(&s, false, &orca);
        CHECK(r == INGEST_RESOLVE_COLLISION, "collision -> COLLISION resolve");
        CHECK(orca == false, "collision keeps MPW binding (fail-loud, not flip)");
        remove(p);
    }

    /* ---- (6) --dialect-orca master override pins ORCA ---- */
    {
        const char *p = write_temp("forced",
            "boot_code PROC temporg $000800\n"   /* pure MPW markers */
            "          ENTRY  x\n");
        ingest_scan_t s; bool orca = false;
        CHECK(ingest_scan_file(p, &s), "scan forced file");
        ingest_resolve_t r = ingest_resolve(&s, true /*force_orca*/, &orca);
        CHECK(r == INGEST_RESOLVE_AUTO_ORCA, "force_orca -> AUTO-ORCA");
        CHECK(orca == true, "force_orca pins ORCA despite MPW markers");
        remove(p);
    }

    /* ---- (7) manifest JSON correctness ---- */
    {
        ingest_manifest_t m;
        ingest_manifest_init(&m);
        m.active = true;

        /* write_temp returns a STATIC buffer; copy each path before the next
         * call clobbers it. */
        char pm[512], po[512];
        snprintf(pm, sizeof(pm), "%s", write_temp("manmpw",
            "boot_code PROC temporg $0\n          ENTRY x\n          mcopy m\n"));
        snprintf(po, sizeof(po), "%s", write_temp("manorca",
            "          keep o\n C gequ $1\n          aif .l\n          ago .d\n"));
        ingest_scan_t sm, so;
        ingest_scan_file(pm, &sm);
        ingest_scan_file(po, &so);
        ingest_manifest_record(&m, pm, &sm);
        ingest_manifest_record(&m, po, &so);
        /* bump a couple of dispositions onto the most-recent record */
        ingest_manifest_bump(&m, INGEST_DISP_KNOWN_NOOP);
        CHECK(m.count == 2, "manifest recorded 2 files");
        CHECK(m.rec[0].dialect_orca == false, "rec0 MPW");
        CHECK(m.rec[1].dialect_orca == true, "rec1 ORCA");
        CHECK(m.rec[0].disp[INGEST_DISP_ACCEPT_AND_EMIT] == 1,
              "rec0 ACCEPT-AND-EMIT seeded");

        const char *tmp = getenv("TEMP"); if (!tmp) tmp = getenv("TMP");
        if (!tmp) tmp = ".";
        char jpath[512];
        snprintf(jpath, sizeof(jpath), "%s/_ingest_test_manifest.json", tmp);
        CHECK(ingest_manifest_write_json(&m, jpath) == 0, "manifest JSON written");

        /* Read it back and spot-check key tokens (no JSON lib needed). */
        FILE *jf = fopen(jpath, "rb");
        CHECK(jf != NULL, "manifest JSON reopened");
        if (jf) {
            char buf[8192]; size_t n = fread(buf, 1, sizeof(buf) - 1, jf);
            buf[n] = '\0'; fclose(jf);
            CHECK(strstr(buf, "\"item\": \"E-INGEST\"") != NULL, "json has item tag");
            CHECK(strstr(buf, "\"dialect\": \"MPW\"") != NULL, "json has MPW dialect");
            CHECK(strstr(buf, "\"dialect\": \"ORCA\"") != NULL, "json has ORCA dialect");
            CHECK(strstr(buf, "AUTO-MPW") != NULL, "json has AUTO-MPW resolve");
            CHECK(strstr(buf, "AUTO-ORCA") != NULL, "json has AUTO-ORCA resolve");
            CHECK(strstr(buf, "ACCEPT-AND-EMIT") != NULL, "json has disposition histogram");
            CHECK(strstr(buf, "orca_score") != NULL, "json has marker evidence");
        }
        remove(pm); remove(po); remove(jpath);
    }

    /* ---- resolve-name / disp-name coverage ---- */
    CHECK(strcmp(ingest_resolve_name(INGEST_RESOLVE_AUTO_ORCA), "AUTO-ORCA") == 0,
          "resolve_name AUTO-ORCA");
    CHECK(strcmp(ingest_disp_name(INGEST_DISP_FAIL_LOUD), "FAIL-LOUD") == 0,
          "disp_name FAIL-LOUD");

    if (g_fail) {
        fprintf(stderr, "\ntest_ingest: %d CHECK(s) FAILED\n", g_fail);
        return 1;
    }
    fprintf(stderr, "\ntest_ingest: ALL CHECKS PASSED\n");
    return 0;
}
