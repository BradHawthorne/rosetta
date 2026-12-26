/*
 * test_output.c - golden-bytes test for the Apple IIgs resource-fork writer.
 *
 * Pins rez_write_resource_fork()'s on-disk layout to the genuine Apple IIgs
 * resource-fork format (resHeader 140 + resMap + raw data), validated on glass
 * against the real GS/OS Resource Manager. Before this test, NOTHING asserted
 * the output bytes -- which is how the writer silently drifted to a Macintosh-
 * style layout that the IIgs Resource Manager could not parse (it hung). Any
 * future drift back to the wrong format fails here.
 */

#include "rez.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); fails++; } } while (0)

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int main(void) {
    rez_file_t *rf = rez_file_create();
    if (!rf) { fprintf(stderr, "FAIL: rez_file_create\n"); return 1; }

    /* One rPString (type $8006) id 1, data = Pascal string "Hello" (6 bytes). */
    uint8_t data[6] = { 0x05, 0x48, 0x65, 0x6C, 0x6C, 0x6F };
    if (!rez_add_resource(rf, 0x8006, 1, NULL, 0, data, sizeof(data))) {
        fprintf(stderr, "FAIL: rez_add_resource\n");
        rez_file_free(rf);
        return 1;
    }

    const char *path = "test_rez_output.tmp";
    if (!rez_write_resource_fork(rf, path)) {
        fprintf(stderr, "FAIL: rez_write_resource_fork: %s\n", rf->error ? rf->error : "?");
        rez_file_free(rf);
        return 1;
    }

    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "FAIL: reopen output\n"); rez_file_free(rf); return 1; }
    uint8_t buf[512];
    size_t len = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    remove(path);

    /* Layout: [resHeader 140][resMap 338][data 6] = 484 bytes.  Ledger REZ-15: the map
     * allocates 10 index slots beyond the used ones (1 + 10 = 11 records, 116 + 11*20 + 2 =
     * 338) and its free list holds the block from EOF to $FFFFFFFF, as all 49 resource
     * forks in Apple's 6.0.1 release do. */
    CHECK(len == 484, "total fork size == 484");

    /* resHeader @ 0 */
    CHECK(rd32(buf + 0) == 0,   "rFileVersion == 0");
    CHECK(rd32(buf + 4) == 140, "rFileToMap == 140 (NOT 16: a 16 here is the old Mac format)");
    CHECK(rd32(buf + 8) == 338, "rFileMapSize == 338");

    /* resMap fixed header @ 140 */
    const uint8_t *m = buf + 140;
    CHECK(rd32(m + 0)  == 0,   "mapNext == 0 on disk");
    CHECK(rd32(m + 6)  == 140, "mapOffset == 140");
    CHECK(rd32(m + 10) == 338, "mapSize == 338");
    CHECK(rd16(m + 14) == 116, "mapToIndex == 116 (32 + 10*8 + 4)");
    CHECK(rd32(m + 20) == 11,  "mapIndexSize == 11 (1 used + 10 spare, REZ-15)");
    CHECK(rd32(m + 24) == 1,   "mapIndexUsed == 1");
    CHECK(rd16(m + 28) == 10,  "mapFreeListSize == 10");
    CHECK(rd16(m + 30) == 1,   "mapFreeListUsed == 1 (REZ-15)");
    CHECK(rd32(m + 32) == 484 && rd32(m + 36) == 0xFFFFFFFFu - 484,
          "free block from EOF ($1E4) to $FFFFFFFF (REZ-15)");
    CHECK(rd32(m + 116 + 20 * 1) == 0 && rd16(m + 116 + 20 * 11) == 0, "spare index slots and end mark are zero");

    /* resReference index @ 140 + 116 = 256 (20-byte record, 4-byte resID) */
    const uint8_t *r = buf + 256;
    CHECK(rd16(r + 0)  == 0x8006, "resType == 0x8006 (rPString)");
    CHECK(rd32(r + 2)  == 1,      "resID == 1 (4-byte field)");
    CHECK(rd32(r + 6)  == 478,    "resOffset == 478 (absolute)");
    CHECK(rd16(r + 10) == 0,      "resAttr == 0");
    CHECK(rd32(r + 12) == 6,      "resSize == 6");
    CHECK(rd32(r + 16) == 0,      "resHandle == 0 on disk");

    /* resource data @ 478: RAW, no length prefix */
    CHECK(memcmp(buf + 478, data, 6) == 0, "raw resource data (no length prefix)");

    rez_file_free(rf);

    /* ---- Case 2: a NAMED resource emits an rResName ($8014) resource ----
     * The IIgs keys it as id = ($0001<<16)|resType, data = version(1) +
     * nameCount + {namedResID, Str255}. */
    rez_file_t *rf2 = rez_file_create();
    if (!rf2) { fprintf(stderr, "FAIL: rez_file_create 2\n"); return 1; }
    if (!rez_add_resource(rf2, 0x8006, 1, "Greeting", 0, data, sizeof(data))) {
        fprintf(stderr, "FAIL: rez_add_resource named\n"); rez_file_free(rf2); return 1;
    }
    if (!rez_write_resource_fork(rf2, path)) {
        fprintf(stderr, "FAIL: write named fork: %s\n", rf2->error ? rf2->error : "?");
        rez_file_free(rf2); return 1;
    }
    f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "FAIL: reopen named\n"); rez_file_free(rf2); return 1; }
    uint8_t nb[1024];
    size_t nlen = fread(nb, 1, sizeof(nb), f);
    fclose(f);
    remove(path);

    CHECK(nlen == 523, "named fork size == 523 (rPString + rResName, 12 index slots)");
    CHECK(rd32(nb + 140 + 24) == 2, "mapIndexUsed == 2 (resource + rResName)");
    /* sorted by (type,id): rec0 = rPString $8006, rec1 = rResName $8014 @ 256+20 */
    const uint8_t *rn = nb + 256 + 20;
    CHECK(rd16(rn + 0) == 0x8014,     "rec1 type == 0x8014 (rResName)");
    CHECK(rd32(rn + 2) == 0x00018006, "rec1 id == 0x00018006 ((1<<16)|0x8006)");
    uint32_t rn_off = rd32(rn + 6), rn_size = rd32(rn + 12);
    CHECK(rn_size == 19, "rResName blob size == 19");
    if (rn_off + 19 <= nlen) {
        const uint8_t *b = nb + rn_off;
        CHECK(rd16(b + 0) == 1, "rResName version == 1");
        CHECK(rd32(b + 2) == 1, "rResName nameCount == 1");
        CHECK(rd32(b + 6) == 1, "rResName namedResID == 1");
        CHECK(b[10] == 8 && memcmp(b + 11, "Greeting", 8) == 0, "rResName Str255 == 'Greeting'");
    } else {
        CHECK(0, "rResName blob offset in range");
    }
    rez_file_free(rf2);

    /* ---- Case 3: AppleSingle envelope wraps the resource fork (entry id 2) ---- */
    rez_file_t *rf3 = rez_file_create();
    if (!rf3) { fprintf(stderr, "FAIL: rez_file_create 3\n"); return 1; }
    if (!rez_add_resource(rf3, 0x8006, 1, NULL, 0, data, sizeof(data))) {
        fprintf(stderr, "FAIL: rez_add_resource as\n"); rez_file_free(rf3); return 1;
    }
    const char *aspath = "test_rez_output_as.tmp";
    if (!rez_write_applesingle(rf3, aspath)) {
        fprintf(stderr, "FAIL: write applesingle: %s\n", rf3->error ? rf3->error : "?");
        rez_file_free(rf3); return 1;
    }
    f = fopen(aspath, "rb");
    if (!f) { fprintf(stderr, "FAIL: reopen applesingle\n"); rez_file_free(rf3); return 1; }
    uint8_t as[1024];
    size_t aslen = fread(as, 1, sizeof(as), f);
    fclose(f);
    remove(aspath);

    /* AppleSingle is BIG-endian. */
    CHECK(aslen == 38 + 484, "applesingle size == header(38) + fork(484)");
    CHECK(as[0] == 0x00 && as[1] == 0x05 && as[2] == 0x16 && as[3] == 0x00, "AS magic 0x00051600");
    CHECK(as[4] == 0x00 && as[5] == 0x02 && as[6] == 0x00 && as[7] == 0x00, "AS version 0x00020000");
    CHECK(as[24] == 0x00 && as[25] == 0x01, "AS numEntries == 1 (BE)");
    CHECK(as[26] == 0 && as[27] == 0 && as[28] == 0 && as[29] == 2, "AS entryID == 2 (resource fork)");
    CHECK(as[30] == 0 && as[31] == 0 && as[32] == 0 && as[33] == 38, "AS entry offset == 38 (BE)");
    CHECK(as[34] == 0 && as[35] == 0 && as[36] == 0x01 && as[37] == 0xE4, "AS entry length == 484 (BE)");
    /* payload @ 38 is the IIgs resource fork (rFileToMap=140 LE) */
    CHECK(rd32(as + 38 + 4) == 140, "AS payload is the IIgs fork (rFileToMap=140)");
    rez_file_free(rf3);

    /* ---- Case 4: multi-type / multi-name -> sorted index + per-type rResName ----
     * Exercises the (type,id) sort with >1 element, two distinct types, and one
     * rResName resource per named type with nameCount>1 -- the paths a real theme
     * hits that the single-resource cases above do not. */
    rez_file_t *rf4 = rez_file_create();
    if (!rf4) { fprintf(stderr, "FAIL: rez_file_create 4\n"); return 1; }
    uint8_t d2[2] = { 0x01, 0x41 };
    /* inserted out of (type,id) order on purpose, to prove the sort */
    rez_add_resource(rf4, 0x8006, 2, "Beta",  0, d2, sizeof(d2));
    rez_add_resource(rf4, 0x8006, 1, "Alpha", 0, d2, sizeof(d2));
    rez_add_resource(rf4, 0x8009, 5, "Gamma", 0, d2, sizeof(d2));
    rez_add_resource(rf4, 0x8009, 3, NULL,    0, d2, sizeof(d2));
    if (!rez_write_resource_fork(rf4, path)) {
        fprintf(stderr, "FAIL: write multi: %s\n", rf4->error ? rf4->error : "?");
        rez_file_free(rf4); return 1;
    }
    f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "FAIL: reopen multi\n"); rez_file_free(rf4); return 1; }
    uint8_t mb[1024];
    size_t mlen = fread(mb, 1, sizeof(mb), f);
    fclose(f);
    remove(path);

    uint32_t used = rd32(mb + 140 + 24);
    CHECK(used == 6, "multi: mapIndexUsed == 6 (4 resources + 2 rResName)");
    const uint8_t *ix = mb + 256;
    int ok_sorted = 1, saw_rn8006 = 0, saw_rn8009 = 0, first = 1;
    uint16_t prev_type = 0; uint32_t prev_id = 0;
    for (uint32_t r = 0; r < used && (size_t)(256 + (r + 1) * 20) <= mlen; r++) {
        const uint8_t *e = ix + r * 20;
        uint16_t ty = rd16(e + 0);
        uint32_t id = rd32(e + 2);
        if (!first && (ty < prev_type || (ty == prev_type && id < prev_id))) ok_sorted = 0;
        prev_type = ty; prev_id = id; first = 0;
        if (ty == 0x8014 && id == 0x00018006) {
            saw_rn8006 = 1;
            CHECK(rd32(mb + rd32(e + 6) + 2) == 2, "rResName($8006) nameCount == 2");
        }
        if (ty == 0x8014 && id == 0x00018009) {
            saw_rn8009 = 1;
            CHECK(rd32(mb + rd32(e + 6) + 2) == 1, "rResName($8009) nameCount == 1");
        }
    }
    CHECK(ok_sorted,  "multi: index sorted ascending by (type,id)");
    CHECK(saw_rn8006, "multi: rResName for $8006 present (id $00018006)");
    CHECK(saw_rn8009, "multi: rResName for $8009 present (id $00018009)");
    rez_file_free(rf4);

    /* ---- Case 5 (Ledger REZ-16): data in DEFINITION order, index sorted ----
     * Apple's SOUND CDEV defines rIcon, then `read rCDEVCode`, then `read
     * rCodeResource`, then rCDEVFlags ...; its index is sorted by (type,id) but
     * the data blocks follow the source: rCDEVCode ($8018) before rCodeResource
     * ($8017), CTLTMP 2 before CTLTMP 1. */
    rez_file_t *rf5 = rez_file_create();
    if (!rf5) { fprintf(stderr, "FAIL: rez_file_create 5\n"); return 1; }
    uint8_t dA[3] = { 0xAA, 0xAA, 0xAA }, dB[2] = { 0xBB, 0xBB };
    rez_add_resource(rf5, 0x8018, 1, NULL, 0, dA, sizeof(dA));   /* defined first  */
    rez_add_resource(rf5, 0x8017, 1, NULL, 0, dB, sizeof(dB));   /* defined second */
    if (!rez_write_resource_fork(rf5, path)) {
        fprintf(stderr, "FAIL: write order: %s\n", rf5->error ? rf5->error : "?");
        rez_file_free(rf5); return 1;
    }
    f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "FAIL: reopen order\n"); rez_file_free(rf5); return 1; }
    uint8_t ob[1024];
    size_t olen = fread(ob, 1, sizeof(ob), f);
    fclose(f);
    remove(path);
    /* map: 116 + (2+10)*20 + 2 = 358; data from 140 + 358 = 498 */
    CHECK(olen == 498 + 5, "order: fork size == 503");
    CHECK(rd16(ob + 256) == 0x8017 && rd16(ob + 276) == 0x8018, "order: index sorted ($8017, $8018)");
    CHECK(rd32(ob + 256 + 6) == 501 && rd32(ob + 276 + 6) == 498,
          "order: $8018's data (defined first) at 498, $8017's at 501 (REZ-16)");
    CHECK(olen >= 503 && ob[498] == 0xAA && ob[501] == 0xBB, "order: data bytes in definition order");
    rez_file_free(rf5);

    /* ---- Case 6 (Ledger REZ-20): an rResName defined in the source goes last ----
     * Twelve of Disk_4/SYSTEM/SOUNDS come from A.U.G/CtlPanel/SoundCDEV/Sounds;
     * ten define `data $8014 (0x18024)` and then `data $8024 (id)`.  Apple's
     * forks hold the $8024 data first and the rResName data last, as for the
     * synthetic rResName resources of REZ-16. */
    rez_file_t *rf6 = rez_file_create();
    if (!rf6) { fprintf(stderr, "FAIL: rez_file_create 6\n"); return 1; }
    uint8_t dN[2] = { 0xCC, 0xCC }, dS[3] = { 0xDD, 0xDD, 0xDD };
    rez_add_resource(rf6, 0x8014, 0x18024, NULL, 0, dN, sizeof(dN));  /* defined first  */
    rez_add_resource(rf6, 0x8024, 0xF, NULL, 0, dS, sizeof(dS));      /* defined second */
    if (!rez_write_resource_fork(rf6, path)) {
        fprintf(stderr, "FAIL: write resname: %s\n", rf6->error ? rf6->error : "?");
        rez_file_free(rf6); return 1;
    }
    f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "FAIL: reopen resname\n"); rez_file_free(rf6); return 1; }
    olen = fread(ob, 1, sizeof(ob), f);
    fclose(f);
    remove(path);
    CHECK(olen == 498 + 5, "resname: fork size == 503");
    CHECK(rd16(ob + 256) == 0x8014 && rd16(ob + 276) == 0x8024, "resname: index sorted ($8014, $8024)");
    CHECK(rd32(ob + 276 + 6) == 498 && rd32(ob + 256 + 6) == 501,
          "resname: $8024's data at 498, the rResName's last at 501 (REZ-20)");
    CHECK(olen >= 503 && ob[498] == 0xDD && ob[501] == 0xCC, "resname: rResName bytes last");
    rez_file_free(rf6);

    if (fails) { fprintf(stderr, "test_rez_output: %d failure(s)\n", fails); return 1; }
    printf("test_rez_output: OK (IIgs fork + names + AppleSingle + multi-type sort pinned)\n");
    return 0;
}
