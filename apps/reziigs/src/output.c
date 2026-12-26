/*
 * output.c - Resource Output Writers
 * Part of the Rosetta toolchain
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "rez.h"

/*===========================================================================
 * Apple IIgs Resource Fork Format (NOT the Macintosh format)
 *
 * On-disk layout (all multi-byte fields little-endian, 65816):
 *   [ ResHeader : 140 bytes @ 0 ]   rFileVersion(0), rFileToMap, rFileMapSize,
 *                                    rFileMemo[128]
 *   [ ResMap    : @ rFileToMap   ]   32-byte fixed header, then the free list
 *                                    (mapFreeListSize*8 + 4-byte end mark), then
 *                                    the resReference index (sorted by type,id),
 *                                    then a 2-byte end-of-references mark
 *   [ Resource data : raw blobs  ]   each at its absolute resOffset, NO length
 *                                    prefix (size lives in the resReference)
 *
 * Derived byte-for-byte from the GS/OS 6.0.1 Resource Manager source
 * (GSToolbox/ResourceMgr/Resource.a) and validated against a real Finder
 * resource fork (mapToIndex 116 = 32 + 10*8 + 4; mapSize = mapToIndex + n*20 + 2).
 * The genuine IIgs Resource Manager parses this; the old Mac-style layout this
 * file used to emit hung the RM (it walked the map as IIgs records and looped).
 *
 * resReference (index entry) = 20 bytes:
 *   resType(u16) resID(u32) resOffset(u32 absolute) resAttr(u16) resSize(u32)
 *   resHandle(u32 = 0 on disk)
 *
 * Resource names: the IIgs stores names in separate rResName ($8014) resources,
 * NOT inline.  build_resname_blob() (below) emits one synthetic rResName ($8014)
 * resource per named type, so a `resource rFoo (id, "name") { ... }` declaration
 * now produces a real on-disk name table the IIgs Resource Manager can read.
 * (The stale earlier note here claimed names were "not yet emitted" — they are;
 * test_output.c case 2 pins the rResName emission.)
 *===========================================================================*/

/* Sortable reference: the index must be ordered by (resType, then resID). */
typedef struct {
    uint16_t       type;
    uint32_t       id;
    uint16_t       attr;
    const uint8_t *data;
    uint32_t       size;
    uint32_t       rel;     /* REZ-16: offset in the data region, definition order */
} res_ref_entry_t;

static int res_ref_cmp(const void *a, const void *b) {
    const res_ref_entry_t *ra = (const res_ref_entry_t *)a;
    const res_ref_entry_t *rb = (const res_ref_entry_t *)b;
    if (ra->type != rb->type) return (ra->type < rb->type) ? -1 : 1;
    if (ra->id   != rb->id)   return (ra->id   < rb->id)   ? -1 : 1;
    return 0;
}

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

static void write_u16_le(uint8_t *buf, uint16_t val) {
    buf[0] = val & 0xFF;
    buf[1] = (val >> 8) & 0xFF;
}

static void write_u32_le(uint8_t *buf, uint32_t val) {
    buf[0] = val & 0xFF;
    buf[1] = (val >> 8) & 0xFF;
    buf[2] = (val >> 16) & 0xFF;
    buf[3] = (val >> 24) & 0xFF;
}

static bool rez_set_error(rez_file_t *rf, const char *msg) {
    if (!rf || !msg) return false;
    free(rf->error);
    rf->error = malloc(strlen(msg) + 1);
    if (!rf->error) return false;
    memcpy(rf->error, msg, strlen(msg) + 1);
    return false;
}

/*===========================================================================
 * Resource Fork Output
 *===========================================================================*/

/* Build the rResName ($8014) blob for one type's named resources. The IIgs
 * Resource Manager keys it as id = ($0001 << 16) | resType, with data:
 *   version(u16)=1, nameCount(u32), then per name { namedResID(u32), Str255 }.
 * (Verified from the GS/OS Resource Manager source: RMLoadNamedResource loads
 *  rResName id ($0001<<16)|type and walks these entries.) Returns a malloc'd
 * blob (caller frees) + its size, or NULL if the type has no named resources. */
static uint8_t *build_resname_blob(rez_file_t *rf, uint16_t type, uint32_t *out_size) {
    uint32_t count = 0;
    size_t   total = 6;  /* version(2) + nameCount(4) */
    for (size_t i = 0; i < rf->count; i++) {
        if (rf->resources[i].type == type && rf->resources[i].name) {
            size_t nl = strlen(rf->resources[i].name);
            if (nl > 255) nl = 255;
            total += 4 + 1 + nl;   /* namedResID + pascal length + chars */
            count++;
        }
    }
    if (count == 0) return NULL;

    uint8_t *blob = malloc(total);
    if (!blob) return NULL;
    write_u16_le(blob + 0, 1);          /* rResName format version */
    write_u32_le(blob + 2, count);      /* nameCount               */
    size_t off = 6;
    for (size_t i = 0; i < rf->count; i++) {
        if (rf->resources[i].type == type && rf->resources[i].name) {
            size_t nl = strlen(rf->resources[i].name);
            if (nl > 255) nl = 255;
            write_u32_le(blob + off, rf->resources[i].id);   /* namedResID    */
            off += 4;
            blob[off++] = (uint8_t)nl;                        /* Str255 length */
            memcpy(blob + off, rf->resources[i].name, nl);
            off += nl;
        }
    }
    *out_size = (uint32_t)total;
    return blob;
}

bool rez_write_resource_fork(rez_file_t *rf, const char *output_path) {
    if (!rf || !output_path) return false;

    size_t n = rf->count;

    /* Each resource type that has named resources gets one synthetic rResName
     * ($8014) resource so the IIgs Resource Manager can resolve names. Collect
     * the distinct named types. */
    uint16_t *named_types = malloc((n ? n : 1) * sizeof(uint16_t));
    if (!named_types) return rez_set_error(rf, "Out of memory");
    int num_named = 0;
    for (size_t i = 0; i < n; i++) {
        if (!rf->resources[i].name) continue;
        bool seen = false;
        for (int k = 0; k < num_named; k++) {
            if (named_types[k] == rf->resources[i].type) { seen = true; break; }
        }
        if (!seen) named_types[num_named++] = rf->resources[i].type;
    }

    size_t nrefs = n + (size_t)num_named;

    res_ref_entry_t *refs = malloc((nrefs ? nrefs : 1) * sizeof(res_ref_entry_t));
    uint8_t **owned = calloc((size_t)(num_named ? num_named : 1), sizeof(uint8_t *));
    if (!refs || !owned) {
        free(refs); free(owned); free(named_types);
        return rez_set_error(rf, "Out of memory");
    }

    /* Original resources. */
    for (size_t i = 0; i < n; i++) {
        if (rf->resources[i].data_size > UINT32_MAX) {
            free(refs); free(owned); free(named_types);
            return rez_set_error(rf, "Resource entry too large for output format");
        }
        refs[i].type = rf->resources[i].type;
        refs[i].id   = rf->resources[i].id;
        refs[i].attr = rf->resources[i].attr;
        refs[i].data = rf->resources[i].data;
        refs[i].size = (uint32_t)rf->resources[i].data_size;
    }

    /* Synthetic rResName resources (one per named type). */
    for (int k = 0; k < num_named; k++) {
        uint32_t blob_size = 0;
        uint8_t *blob = build_resname_blob(rf, named_types[k], &blob_size);
        if (!blob) {
            for (int j = 0; j < k; j++) free(owned[j]);
            free(refs); free(owned); free(named_types);
            return rez_set_error(rf, "Out of memory");
        }
        owned[k] = blob;
        size_t r = n + (size_t)k;
        refs[r].type = 0x8014;                          /* rResName               */
        refs[r].id   = 0x00010000u | named_types[k];    /* RM keying: hi=1, lo=type */
        refs[r].attr = 0;
        refs[r].data = blob;
        refs[r].size = blob_size;
    }
    free(named_types);

    /* Ledger REZ-16.  The data blocks follow DEFINITION order (the synthetic
     * rResName resources last); only the index is sorted.  Apple's SOUND CDEV
     * has rCDEVCode ($8018, read second) ahead of rCodeResource ($8017, read
     * third) and CTLTMP 2 ahead of CTLTMP 1, as Sound.r defines them. */
    /* Ledger REZ-20.  An rResName ($8014) the source defines goes last too:
     * ten of Disk_4/SYSTEM/SOUNDS define `data $8014 (0x18024)` ahead of their
     * `data $8024`, and Apple's forks hold the $8024 data first.  So every
     * rResName's data follows all other data, each group in definition order. */
    {
        uint64_t rel = 0;
        for (int pass = 0; pass < 2; pass++) {
            for (size_t i = 0; i < nrefs; i++) {
                if ((refs[i].type == 0x8014) != (pass == 1)) continue;
                refs[i].rel = (uint32_t)rel;
                rel += refs[i].size;
            }
        }
    }
    qsort(refs, nrefs, sizeof(res_ref_entry_t), res_ref_cmp);

    /* Layout (Apple IIgs): [resHeader 140][resMap][data]. */
    const uint32_t HDR_SIZE     = 140;                  /* resHeader              */
    const uint32_t MAP_HDR      = 32;                   /* resMap fixed header    */
    const uint16_t FREE_SLOTS   = 10;                   /* mapFreeListSize        */
    const uint32_t FREE_BYTES   = (uint32_t)FREE_SLOTS * 8 + 4;      /* +4 end mark */
    const uint16_t MAP_TO_INDEX = (uint16_t)(MAP_HDR + FREE_BYTES);  /* = 116      */

    /* Ledger REZ-15.  Every resource fork in Apple's 6.0.1 release (49 of 49)
     * allocates 10 index records beyond the used ones and lists one free block,
     * from the end of the file to $FFFFFFFF, as the Resource Manager leaves a
     * fork it has written. */
    const uint32_t SPARE_REFS   = 10;
    uint64_t index_slots = (uint64_t)nrefs + SPARE_REFS;
    uint64_t index_bytes = index_slots * 20;
    uint64_t map_size    = (uint64_t)MAP_TO_INDEX + index_bytes + 2; /* +2 end-of-refs */
    uint64_t map_offset  = HDR_SIZE;                    /* map right after header */
    uint64_t data_start  = map_offset + map_size;

    uint64_t data_total = 0;
    for (size_t i = 0; i < nrefs; i++) data_total += refs[i].size;
    uint64_t total = data_start + data_total;

    if (total > UINT32_MAX) {
        for (int k = 0; k < num_named; k++) free(owned[k]);
        free(refs); free(owned);
        return rez_set_error(rf, "Resource file too large for output format");
    }

    uint8_t *buf = calloc((size_t)(total ? total : 1), 1);
    if (!buf) {
        for (int k = 0; k < num_named; k++) free(owned[k]);
        free(refs); free(owned);
        return rez_set_error(rf, "Out of memory");
    }

    /* --- resHeader (140 bytes) --- */
    write_u32_le(buf + 0, 0);                        /* rFileVersion = 0          */
    write_u32_le(buf + 4, (uint32_t)map_offset);     /* rFileToMap                */
    write_u32_le(buf + 8, (uint32_t)map_size);       /* rFileMapSize              */
    /* rFileMemo[128] @ +12.  Apple's shipped forks fill it with Mac-side
     * catalog information; the Resource Manager never reads it.  Ledger
     * REZ-20 / ROS-2: with -t/-c we write it in the layout measured on seven
     * shipped forks (Disk_1 INSTALLER, and GENERAL, RAM, SLOTS, SYS.RESOURCES,
     * CONTROLPANEL and EASYMOUNT from gssquared-fork corpus/gsos601.po):
     *   memo+36    p-string: the final product name (at most 21 characters,
     *              so the first copy below ends before memo+70)
     *   +len       02 00 00 00
     *   +4         type(4) creator(4)      e.g. 70 B3 DB 07 'pdos'
     *   memo+70    type(4) creator(4) again, at a FIXED offset (before
     *              2026-12-16 it was name-relative, right only for a 9-character
     *              name such as Installer)
     *   memo+0x66  a Mac date, big-endian seconds since 1904: written from
     *              SOURCE_DATE_EPOCH when that is set, else left zero, so a
     *              build stays reproducible
     *   memo+0x6E  the resource fork length, big-endian 32-bit (all seven
     *              forks hold their length at memo+0x70 with memo+0x6E..0x6F
     *              zero; none is 64K or more, so the width is HFS's 4 bytes)
     * Two words are not written: memo+66 (nonzero only in the CDEVs, e.g.
     * GENERAL 30 44) and memo+0x6C (CONTROLPANEL 3B 06, EASYMOUNT 24 05);
     * no source or reference gives their meaning.  Without -t/-c the memo
     * stays zero, as before. */
    if (rf->has_finder_info) {
        uint8_t *memo = buf + 12;
        size_t nlen = strlen(rf->memo_name);
        if (nlen > 21) nlen = 21;
        size_t o = 36;
        memo[o++] = (uint8_t)nlen;
        memcpy(memo + o, rf->memo_name, nlen);
        o += nlen;
        memo[o] = 0x02;                      /* 02 00 00 00 */
        o += 4;
        memcpy(memo + o, rf->finder_type, 4);
        memcpy(memo + o + 4, rf->finder_creator, 4);
        memcpy(memo + 70, rf->finder_type, 4);
        memcpy(memo + 74, rf->finder_creator, 4);
        const char *sde = getenv("SOURCE_DATE_EPOCH");
        if (sde && *sde) {
            char *end = NULL;
            unsigned long long unix_s = strtoull(sde, &end, 10);
            if (end && *end == '\0') {
                uint32_t mac = (uint32_t)(unix_s + 2082844800ULL);
                memo[0x66] = (uint8_t)(mac >> 24); memo[0x67] = (uint8_t)(mac >> 16);
                memo[0x68] = (uint8_t)(mac >> 8);  memo[0x69] = (uint8_t)mac;
            }
        }
        uint32_t flen = (uint32_t)total;
        memo[0x6E] = (uint8_t)(flen >> 24); memo[0x6F] = (uint8_t)(flen >> 16);
        memo[0x70] = (uint8_t)(flen >> 8);  memo[0x71] = (uint8_t)flen;
    }

    /* --- resMap fixed header (32 bytes) @ map_offset --- */
    uint8_t *m = buf + map_offset;
    write_u32_le(m + 0,  0);                         /* mapNext (0 on disk)       */
    write_u16_le(m + 4,  0);                         /* mapFlag (0 on disk)       */
    write_u32_le(m + 6,  (uint32_t)map_offset);      /* mapOffset (own file pos)  */
    write_u32_le(m + 10, (uint32_t)map_size);        /* mapSize                   */
    write_u16_le(m + 14, MAP_TO_INDEX);              /* mapToIndex (from map)     */
    write_u16_le(m + 16, 0);                         /* mapFileNum (0 on disk)    */
    write_u16_le(m + 18, 0);                         /* mapID (0 on disk)         */
    write_u32_le(m + 20, (uint32_t)index_slots);     /* mapIndexSize (allocated)  */
    write_u32_le(m + 24, (uint32_t)nrefs);           /* mapIndexUsed              */
    write_u16_le(m + 28, FREE_SLOTS);                /* mapFreeListSize           */
    write_u16_le(m + 30, 1);                         /* mapFreeListUsed (REZ-15)  */
    write_u32_le(m + 32, (uint32_t)total);           /* free block: from EOF ...  */
    write_u32_le(m + 36, 0xFFFFFFFFu - (uint32_t)total); /* ... to $FFFFFFFF      */
    /* the other free slots, the spare index records and the end marks stay zero */

    /* --- resReference index (20 bytes each), sorted by (type,id) --- */
    uint8_t *idx = buf + map_offset + MAP_TO_INDEX;
    for (size_t i = 0; i < nrefs; i++) {
        uint8_t *r = idx + i * 20;
        write_u16_le(r + 0,  refs[i].type);
        write_u32_le(r + 2,  refs[i].id);
        write_u32_le(r + 6,  (uint32_t)data_start + refs[i].rel); /* resOffset (absolute) */
        write_u16_le(r + 10, refs[i].attr);
        write_u32_le(r + 12, refs[i].size);
        write_u32_le(r + 16, 0);                     /* resHandle = 0 on disk     */
    }
    /* 2-byte end-of-references mark @ idx + nrefs*20 stays zero */

    /* --- resource data region (raw blobs, NO length prefix), definition order --- */
    for (size_t i = 0; i < nrefs; i++) {
        if (refs[i].size && refs[i].data) {
            memcpy(buf + data_start + refs[i].rel, refs[i].data, refs[i].size);
        }
    }

    /* Write the whole fork in one shot. */
    FILE *f = fopen(output_path, "wb");
    if (!f) {
        char errmsg[512];
        snprintf(errmsg, sizeof(errmsg), "Cannot create file: %s", output_path);
        for (int k = 0; k < num_named; k++) free(owned[k]);
        free(buf); free(refs); free(owned);
        return rez_set_error(rf, errmsg);
    }
    size_t wrote = fwrite(buf, 1, (size_t)total, f);
    int io_err = ferror(f);
    fclose(f);
    for (int k = 0; k < num_named; k++) free(owned[k]);
    free(buf); free(refs); free(owned);

    if (wrote != (size_t)total || io_err) {
        return rez_set_error(rf, "Write error (disk full or I/O failure)");
    }
    return true;
}

/*===========================================================================
 * AppleSingle Output
 *===========================================================================*/

#define APPLESINGLE_MAGIC 0x00051600
#define APPLESINGLE_VERSION 0x00020000

/* Wrap the IIgs resource fork in an AppleSingle v2 envelope (one entry, id 2 =
 * resource fork). NOTE AppleSingle fields are BIG-endian (the resource-fork
 * payload itself stays little-endian IIgs format). This lets a resource fork
 * travel through systems that do not preserve forks. */
bool rez_write_applesingle(rez_file_t *rf, const char *output_path) {
    if (!rf || !output_path) return false;

    /* Build the resource fork via the (correct) IIgs writer into a temp file,
     * then read it back as the AppleSingle resource-fork payload. */
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.asx", output_path);
    if (!rez_write_resource_fork(rf, tmp)) return false;   /* error already set */

    FILE *tf = fopen(tmp, "rb");
    if (!tf) { remove(tmp); return rez_set_error(rf, "AppleSingle: cannot reopen fork"); }
    fseek(tf, 0, SEEK_END);
    long rlen = ftell(tf);
    fseek(tf, 0, SEEK_SET);
    if (rlen < 0) { fclose(tf); remove(tmp); return rez_set_error(rf, "AppleSingle: bad fork size"); }
    uint8_t *rfork = malloc((size_t)rlen ? (size_t)rlen : 1);
    if (!rfork) { fclose(tf); remove(tmp); return rez_set_error(rf, "Out of memory"); }
    size_t got = fread(rfork, 1, (size_t)rlen, tf);
    fclose(tf);
    remove(tmp);
    if (got != (size_t)rlen) { free(rfork); return rez_set_error(rf, "AppleSingle: short read"); }

    /* AppleSingle header (24) + numEntries(2) + 1 entry descriptor(12) = 38. */
    const uint32_t entry_off = 38;        /* resource-fork data starts here */
    uint8_t hdr[38];
    hdr[0] = 0x00; hdr[1] = 0x05; hdr[2] = 0x16; hdr[3] = 0x00;   /* magic 0x00051600   */
    hdr[4] = 0x00; hdr[5] = 0x02; hdr[6] = 0x00; hdr[7] = 0x00;   /* version 0x00020000 */
    memset(hdr + 8, 0, 16);                                       /* 16-byte filler     */
    hdr[24] = 0x00; hdr[25] = 0x01;                               /* numEntries = 1 (BE)*/
    hdr[26] = 0x00; hdr[27] = 0x00; hdr[28] = 0x00; hdr[29] = 0x02;          /* entryID = 2 (rfork) */
    hdr[30] = (uint8_t)(entry_off >> 24); hdr[31] = (uint8_t)(entry_off >> 16);
    hdr[32] = (uint8_t)(entry_off >> 8);  hdr[33] = (uint8_t)entry_off;      /* offset (BE) */
    hdr[34] = (uint8_t)((uint32_t)rlen >> 24); hdr[35] = (uint8_t)((uint32_t)rlen >> 16);
    hdr[36] = (uint8_t)((uint32_t)rlen >> 8);  hdr[37] = (uint8_t)rlen;      /* length (BE) */

    FILE *f = fopen(output_path, "wb");
    if (!f) { free(rfork); return rez_set_error(rf, "Cannot create AppleSingle file"); }
    size_t w1 = fwrite(hdr, 1, sizeof(hdr), f);
    size_t w2 = fwrite(rfork, 1, (size_t)rlen, f);
    int io_err = ferror(f);
    fclose(f);
    free(rfork);
    if (w1 != sizeof(hdr) || w2 != (size_t)rlen || io_err) {
        return rez_set_error(rf, "AppleSingle: write error");
    }
    return true;
}

/*===========================================================================
 * Binary Output (Raw Resource Data)
 *===========================================================================*/

bool rez_write_binary(rez_file_t *rf, const char *output_path) {
    if (!rf || !output_path) return false;

    FILE *f = fopen(output_path, "wb");
    if (!f) {
        char errmsg[512];
        snprintf(errmsg, sizeof(errmsg), "Cannot create file: %s", output_path);
        rez_set_error(rf, errmsg);
        return false;
    }

    bool success = false;
    if (rf->count > UINT32_MAX) {
        rez_set_error(rf, "Resource count too large for binary output");
        goto cleanup_binary;
    }

    /* Write simple header: count, then type/id/size/data for each */
    uint8_t header[4];
    write_u32_le(header, (uint32_t)rf->count);
    fwrite(header, 1, 4, f);

    for (size_t i = 0; i < rf->count; i++) {
        if (rf->resources[i].data_size > UINT32_MAX) {
            rez_set_error(rf, "Resource entry too large for binary output");
            goto cleanup_binary;
        }

        uint8_t res_header[12];
        write_u16_le(res_header + 0, rf->resources[i].type);
        write_u16_le(res_header + 2, rf->resources[i].attr);
        write_u32_le(res_header + 4, rf->resources[i].id);
        write_u32_le(res_header + 8, (uint32_t)rf->resources[i].data_size);
        fwrite(res_header, 1, 12, f);

        if (rf->resources[i].data && rf->resources[i].data_size > 0) {
            fwrite(rf->resources[i].data, 1, rf->resources[i].data_size, f);
        }
    }

    /* Check for I/O errors from all fwrite calls */
    if (ferror(f)) {
        rez_set_error(rf, "Write error (disk full or I/O failure)");
        goto cleanup_binary;
    }

    success = true;

cleanup_binary:
    fclose(f);
    return success;
}
