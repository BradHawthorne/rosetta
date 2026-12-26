/**
 * @file archive.c
 * @brief Apple IIgs Library Archive Support
 *
 * Ported from project_rosetta/linker/src/archive.c
 * Standalone implementation using liblink types.
 */

#include "liblink.h"
#include <stdarg.h>

/*===========================================================================
 * Internal Helpers
 *===========================================================================*/

static void set_error(liblink_archive_t *archive, const char *fmt, ...) {
    if (!archive) return;

    if (archive->error) {
        free(archive->error);
        archive->error = NULL;
    }

    va_list args;
    va_start(args, fmt);

    va_list args_copy;
    va_copy(args_copy, args);
    int needed = vsnprintf(NULL, 0, fmt, args_copy);
    va_end(args_copy);

    if (needed >= 0) {
        archive->error = malloc((size_t)needed + 1);
        if (archive->error) {
            vsnprintf(archive->error, (size_t)needed + 1, fmt, args);
        }
    }

    va_end(args);
}

static bool add_symbol(liblink_archive_t *archive, const liblink_archive_symbol_t *sym) {
    if (archive->symbol_count >= archive->symbol_capacity) {
        size_t new_cap = archive->symbol_capacity ? archive->symbol_capacity * 2 : 64;
        liblink_archive_symbol_t *new_syms = realloc(
            archive->symbols,
            new_cap * sizeof(liblink_archive_symbol_t)
        );
        if (!new_syms) {
            set_error(archive, "Failed to allocate symbol table");
            return false;
        }
        archive->symbols = new_syms;
        archive->symbol_capacity = new_cap;
    }

    archive->symbols[archive->symbol_count++] = *sym;
    return true;
}

static bool add_segment_ref(liblink_archive_t *archive, const liblink_archive_segment_ref_t *seg) {
    if (archive->segment_count >= archive->segment_capacity) {
        size_t new_cap = archive->segment_capacity ? archive->segment_capacity * 2 : 32;
        liblink_archive_segment_ref_t *new_segs = realloc(
            archive->segments,
            new_cap * sizeof(liblink_archive_segment_ref_t)
        );
        if (!new_segs) {
            set_error(archive, "Failed to allocate segment table");
            return false;
        }
        archive->segments = new_segs;
        archive->segment_capacity = new_cap;
    }

    archive->segments[archive->segment_count++] = *seg;
    return true;
}

/*===========================================================================
 * LIBDICT Parsing
 *===========================================================================*/

static bool parse_libdict(liblink_archive_t *archive, const uint8_t *data, size_t size) {
    const uint8_t *p = data;
    const uint8_t *end = data + size;

    while (p < end) {
        if (p + 1 > end) break;

        uint8_t private_flag = *p++;

        if (p >= end) break;
        uint8_t name_len = *p++;

        if (p + name_len > end) {
            set_error(archive, "LIBDICT name extends past end");
            return false;
        }

        liblink_archive_symbol_t sym;
        memset(&sym, 0, sizeof(sym));
        sym.is_private = (private_flag != 0);

        memcpy(sym.name, p, name_len);
        sym.name[name_len] = '\0';
        p += name_len;

        if (p + 4 > end) {
            set_error(archive, "LIBDICT entry incomplete");
            return false;
        }

        sym.file_num = liblink_read_u16_le(p); p += 2;
        sym.segment_num = liblink_read_u16_le(p); p += 2;

        if (!add_symbol(archive, &sym)) {
            return false;
        }
    }

    return true;
}

/* ORCA MakeLib's static-library index is three LCONST payloads followed by END:
 * source filenames, 12-byte symbol entries, and Pascal symbol names. Entries
 * contain name offset32 / source file16 / private16 / absolute segment offset32.
 * This is not the runtime-library ENTRY record. Keep source file IDs intact;
 * they are not historical Rosetta member ordinals or segment header numbers. */
/* `want_file` (LNK-74): also match an entry private to that source file, as
 * ORCA Linker NeedSegment does for a reference from a segment of that file;
 * `wanted_file` / `wanted_priv` (may be NULL) receive the entry's. */
static bool parse_orca_libdict(liblink_archive_t *archive,
                              const uint8_t *data, size_t size,
                              const char *wanted, uint32_t *wanted_offset,
                              uint16_t want_file, uint16_t *wanted_file,
                              bool *wanted_priv) {
    const uint8_t *table[3];
    size_t lengths[3], pos = 0;
    uint8_t file_ids[8192] = {0};
    for (size_t t = 0; t < 3; ++t) {
        if (size - pos < 5 || data[pos] != 0xF2) {
            set_error(archive, "LIBDICT requires three LCONST tables");
            return false;
        }
        uint32_t length = liblink_read_u32_le(data + pos + 1);
        pos += 5;
        if (length > size - pos) {
            set_error(archive, "LIBDICT LCONST exceeds dictionary bounds");
            return false;
        }
        table[t] = data + pos;
        lengths[t] = length;
        pos += length;
    }
    if (size - pos != 1 || data[pos] != 0) {
        set_error(archive, "LIBDICT requires END after its three tables");
        return false;
    }
    for (pos = 0; pos < lengths[0];) {
        if (lengths[0] - pos < 3) {
            set_error(archive, "LIBDICT source-file entry is truncated");
            return false;
        }
        uint16_t id = liblink_read_u16_le(table[0] + pos);
        size_t n = table[0][pos + 2];
        pos += 3;
        if (!id || !n || n > lengths[0] - pos ||
            memchr(table[0] + pos, 0, n) ||
            (file_ids[id / 8] & (1u << (id % 8)))) {
            set_error(archive, "LIBDICT source-file entry is invalid");
            return false;
        }
        file_ids[id / 8] |= (uint8_t)(1u << (id % 8));
        pos += n;
    }
    /* Validate the whole name pool, including unreferenced bytes. */
    for (pos = 0; pos < lengths[2];) {
        size_t n = table[2][pos++];
        if (!n || n > lengths[2] - pos || memchr(table[2] + pos, 0, n)) {
            set_error(archive, "LIBDICT symbol name is invalid or truncated");
            return false;
        }
        pos += n;
    }
    if (lengths[1] % 12 != 0) {
        set_error(archive, "LIBDICT symbol table has a partial 12-byte entry");
        return false;
    }
    for (pos = 0; pos < lengths[1]; pos += 12) {
        const uint8_t *entry = table[1] + pos;
        uint32_t name_offset = liblink_read_u32_le(entry);
        uint16_t file_id = liblink_read_u16_le(entry + 4);
        uint32_t target = liblink_read_u32_le(entry + 8);
        size_t name_start = 0;
        while (name_start < lengths[2] && name_start < name_offset)
            name_start += 1 + table[2][name_start];
        if (name_start != name_offset || name_start == lengths[2]) {
            set_error(archive, "LIBDICT name offset does not point to a Pascal name");
            return false;
        }
        if (!(file_ids[file_id / 8] & (1u << (file_id % 8)))) {
            set_error(archive, "LIBDICT symbol refers to an unknown source file");
            return false;
        }
        const liblink_archive_segment_ref_t *ref = NULL;
        for (size_t i = 0; i < archive->segment_count; ++i) {
            if (!archive->segments[i].is_libdict &&
                archive->segments[i].file_offset == target) {
                ref = &archive->segments[i];
                break;
            }
        }
        if (!ref) {
            set_error(archive, "LIBDICT target does not point to an object segment");
            return false;
        }
        liblink_archive_symbol_t sym;
        memset(&sym, 0, sizeof(sym));
        size_t n = table[2][name_start];
        memcpy(sym.name, table[2] + name_start + 1, n);
        sym.file_num = file_id;
        sym.segment_num = ref->segment_num;
        sym.is_private = liblink_read_u16_le(entry + 6) != 0;
        if (!wanted) {
            if (!add_symbol(archive, &sym)) return false;
        } else if ((!sym.is_private || (want_file && sym.file_num == want_file)) &&
                   (archive->case_sensitive ? strcmp(sym.name, wanted) == 0 :
                    liblink_strcasecmp(sym.name, wanted) == 0) &&
                   *wanted_offset == UINT32_MAX) {
            *wanted_offset = target;
            if (wanted_file) *wanted_file = sym.file_num;
            if (wanted_priv) *wanted_priv = sym.is_private;
        }
    }
    return true;
}

static uint8_t *read_libdict_body(liblink_archive_t *archive,
                                const liblink_archive_segment_ref_t *ref,
                                size_t *size) {
    uint8_t header[44];
    if (fseek(archive->fp, ref->file_offset, SEEK_SET) != 0 ||
        fread(header, 1, sizeof(header), archive->fp) != sizeof(header)) {
        set_error(archive, "LIBDICT header cannot be read");
        return NULL;
    }
    uint16_t dispdata = liblink_read_u16_le(header + 42);
    if (dispdata < 44 || dispdata >= ref->segment_size) {
        set_error(archive, "LIBDICT data offset is out of bounds");
        return NULL;
    }
    *size = ref->segment_size - dispdata;
    uint8_t *body = malloc(*size);
    if (!body) {
        set_error(archive, "LIBDICT allocation failed");
        return NULL;
    }
    if (fseek(archive->fp, ref->file_offset + dispdata, SEEK_SET) != 0 ||
        fread(body, 1, *size, archive->fp) != *size) {
        free(body);
        set_error(archive, "LIBDICT body cannot be read");
        return NULL;
    }
    return body;
}

/*===========================================================================
 * Archive Scanning
 *===========================================================================*/

static bool scan_library(liblink_archive_t *archive) {
    FILE *fp = archive->fp;
    if (!fp) {
        set_error(archive, "File not open");
        return false;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        set_error(archive, "LIBDICT/archive file cannot be sized");
        return false;
    }
    long file_size = ftell(fp);
    if (file_size <= 0 || (uint64_t)file_size > UINT32_MAX) {
        set_error(archive, "LIBDICT/archive file size is invalid or unsupported");
        return false;
    }

    long seg_offset = 0;
    while (seg_offset < file_size) {
        if (fseek(fp, seg_offset, SEEK_SET) != 0) {
            set_error(archive, "LIBDICT/archive segment seek failed");
            return false;
        }

        /* Read minimal header */
        uint8_t header[44];
        size_t bytes_read = fread(header, 1, sizeof(header), fp);
        if (bytes_read != sizeof(header)) {
            set_error(archive, "LIBDICT/archive has a truncated segment header at offset %ld",
                      seg_offset);
            return false;
        }
        /* MakeLib converts block-counted v1 objects before writing its v2
         * archive. Do not interpret an unsupported header with v2 offsets or
         * treat an unread tail as optional inter-segment/file padding. */
        if (header[15] != 2 || header[14] != 4 || header[32] != 0) {
            set_error(archive, "LIBDICT/archive unsupported header: VERSION=%u NUMLEN=%u NUMSEX=%u; expected v2/4/little-endian",
                      header[15], header[14], header[32]);
            return false;
        }

        if (header[13] != 0) {
            set_error(archive, "LIBDICT/archive unsupported LABLEN=%u; variable-length labels required",
                      header[13]);
            return false;
        }

        uint32_t bytecnt = liblink_read_u32_le(header + 0);
        uint16_t kind = liblink_read_u16_le(header + 0x14);
        uint16_t segnum = liblink_read_u16_le(header + 0x22);
        uint16_t dispname = liblink_read_u16_le(header + 0x28);
        uint16_t dispdata = liblink_read_u16_le(header + 0x2A);

        if (bytecnt < sizeof(header) || bytecnt > (uint64_t)(file_size - seg_offset)) {
            set_error(archive, "LIBDICT/archive segment header is out of bounds");
            return false;
        }
        if (dispdata < sizeof(header) || dispdata > bytecnt ||
            dispname < sizeof(header) || (uint32_t)dispname + 11 > dispdata) {
            set_error(archive, "LIBDICT/archive segment name/data offsets are out of bounds");
            return false;
        }

        /* DefineSegment may name data or a one-past/end label, not only code.
         * Include reserved storage and allow the endpoint (including empty
         * extent/ENTRY zero), but never invent an address beyond that extent
         * or wrap LENGTH + RESSPC in a 32-bit intermediate. */
        uint64_t extent = (uint64_t)liblink_read_u32_le(header + 8) +
                          liblink_read_u32_le(header + 4);
        if (extent > UINT32_MAX || liblink_read_u32_le(header + 36) > extent) {
            set_error(archive, "LIBDICT/archive ENTRY exceeds segment LENGTH + RESSPC or extent overflows");
            return false;
        }

        /* Read segment name */
        char segname[LIBLINK_ARCHIVE_MAX_NAME] = "";
        if (fseek(fp, seg_offset + dispname + 10, SEEK_SET) != 0) {
            set_error(archive, "LIBDICT/archive segment name cannot be read");
            return false;
        }
        uint8_t name_len = 0;
        if (fread(&name_len, 1, 1, fp) != 1 ||
            (uint32_t)dispname + 11 + name_len > dispdata ||
            fread(segname, 1, name_len, fp) != name_len ||
            memchr(segname, 0, name_len)) {
            set_error(archive, "LIBDICT/archive segment name is truncated or contains NUL");
            return false;
        }
        segname[name_len] = '\0';

        /* Add segment reference.
         *
         * Ledger LNK-04: group segments into MEMBERS. An archive is a
         * concatenation of complete member object files, and each member numbers
         * its own segments from 1, so a segment number that does not increase
         * starts a new member. That is inherent to the format -- it needs no
         * convention agreed with whoever produced the archive, and it does not
         * depend on the LIBDICT's `file_num`, which nothing here can validate.
         * A LIBDICT segment belongs to no member. */
        bool this_is_libdict = ((kind & 0x1F) == 0x08);
        if ((archive->segment_count == 0) != this_is_libdict) {
            set_error(archive, "LIBDICT/archive requires exactly one leading dictionary segment");
            return false;
        }
        if (!this_is_libdict) {
            if (archive->member_seen && segnum <= archive->last_member_segnum) {
                archive->current_member_index++;
            }
            archive->member_seen = true;
            archive->last_member_segnum = segnum;
        }

        liblink_archive_segment_ref_t ref;
        memset(&ref, 0, sizeof(ref));
        ref.segment_num = segnum;
        ref.file_offset = (uint32_t)seg_offset;
        ref.segment_size = bytecnt;
        strncpy(ref.name, segname, LIBLINK_ARCHIVE_MAX_NAME - 1);
        ref.is_loaded = false;
        ref.is_libdict = this_is_libdict;
        ref.member_index = this_is_libdict ? 0xFFFF : archive->current_member_index;

        if (!add_segment_ref(archive, &ref)) {
            return false;
        }

        seg_offset += (long)bytecnt;
    }

    /* Offset-based dictionaries can be validated only after all segment
     * boundaries are known. Historical inline indexes keep their old path. */
    for (size_t i = 0; i < archive->segment_count; ++i) {
        if (!archive->segments[i].is_libdict) continue;
        size_t size;
        uint8_t *body = read_libdict_body(archive, &archive->segments[i], &size);
        if (!body) return false;
        bool ok = body[0] > 1 ?
            parse_orca_libdict(archive, body, size, NULL, NULL, 0, NULL, NULL) :
            parse_libdict(archive, body, size);
        free(body);
        if (!ok) return false;
    }

    return true;
}

/*===========================================================================
 * Public API - Archive Management
 *===========================================================================*/

liblink_archive_t* liblink_archive_open_with_error(const char *filename,
                                                 char *error, size_t error_size) {
    if (error && error_size) error[0] = '\0';
    if (!filename) {
        if (error && error_size) snprintf(error, error_size, "Invalid library filename");
        return NULL;
    }

    liblink_archive_t *archive = calloc(1, sizeof(liblink_archive_t));
    if (!archive) {
        if (error && error_size) snprintf(error, error_size, "Library allocation failed");
        return NULL;
    }

    archive->filename = liblink_strdup(filename);
    if (!archive->filename) {
        set_error(archive, "Library filename allocation failed");
        goto failed;
    }

    archive->fp = fopen(filename, "rb");
    if (!archive->fp) {
        set_error(archive, "Cannot open library file: %s", filename);
        goto failed;
    }

    if (!scan_library(archive)) {
        goto failed;
    }

    return archive;

failed:
    if (error && error_size)
        snprintf(error, error_size, "%s", archive->error ? archive->error :
                 "Library open failed");
    liblink_archive_close(archive);
    return NULL;
}

liblink_archive_t* liblink_archive_open(const char *filename) {
    return liblink_archive_open_with_error(filename, NULL, 0);
}

void liblink_archive_close(liblink_archive_t *archive) {
    if (!archive) return;

    if (archive->fp) fclose(archive->fp);
    if (archive->filename) free(archive->filename);
    if (archive->symbols) free(archive->symbols);
    if (archive->segments) free(archive->segments);
    if (archive->error) free(archive->error);

    free(archive);
}

const char* liblink_archive_get_error(const liblink_archive_t *archive) {
    return archive ? archive->error : "NULL archive";
}

/*===========================================================================
 * Public API - Symbol Lookup
 *===========================================================================*/

const liblink_archive_symbol_t* liblink_archive_find_symbol(
    liblink_archive_t *archive,
    const char *name
) {
    if (!archive || archive->error || !name) return NULL;

    /* Phase 13 — A2: respect the LIBDICT private_flag.  Pre-fix any
     * external reference resolving against this archive could pick up
     * an internal-only (`is_private`) symbol, defeating the visibility
     * contract and leaking implementation details across archive
     * members.  Default API now skips private symbols; if internal
     * intra-archive lookup is ever needed it should use a separate
     * helper that opts in. */
    for (size_t i = 0; i < archive->symbol_count; i++) {
        if (archive->symbols[i].is_private) continue;
        /* Ledger LNK-13: under --case-sensitive the index keys on a C
         * symbol, which distinguishes `_Exit` from `_exit` -- ORCALib ships
         * both, and four more pairs.  The default stays insensitive because
         * asmiigs's does. */
        int cmp = archive->case_sensitive
                      ? strcmp(archive->symbols[i].name, name)
                      : liblink_strcasecmp(archive->symbols[i].name, name);
        if (cmp == 0) {
            return &archive->symbols[i];
        }
    }

    return NULL;
}

bool liblink_archive_has_symbol(liblink_archive_t *archive, const char *name) {
    return liblink_archive_find_symbol(archive, name) != NULL;
}

/*===========================================================================
 * Public API - Segment Extraction
 *===========================================================================*/

static liblink_omf_file_t *extract_ref(liblink_archive_t *archive,
                                     liblink_archive_segment_ref_t *ref) {
    /* Seek and read segment */
    fseek(archive->fp, ref->file_offset, SEEK_SET);

    uint8_t *seg_data = malloc(ref->segment_size);
    if (!seg_data) {
        set_error(archive, "Failed to allocate segment data");
        return NULL;
    }

    if (fread(seg_data, 1, ref->segment_size, archive->fp) != ref->segment_size) {
        free(seg_data);
        set_error(archive, "Failed to read segment data");
        return NULL;
    }

    /* Parse segment using lib65816 - returns liblink_omf_file_t containing the segment */
    liblink_omf_file_t *omf = liblink_omf_file_read_mem(seg_data, ref->segment_size);
    free(seg_data);

    if (!omf) {
        set_error(archive, "Failed to parse extracted segment");
        return NULL;
    }

    if (omf->has_error) {
        set_error(archive, "Error parsing segment: %s", omf->error);
        liblink_omf_file_free(omf);
        return NULL;
    }

    ref->is_loaded = true;
    return omf;
}

liblink_omf_file_t* liblink_archive_extract_segment(
    liblink_archive_t *archive, uint16_t segment_num
) {
    if (!archive || !archive->fp || archive->error) return NULL;
    for (size_t i = 0; i < archive->segment_count; i++) {
        if (archive->segments[i].segment_num == segment_num)
            return extract_ref(archive, &archive->segments[i]);
    }
    set_error(archive, "Segment %u not found in library", segment_num);
    return NULL;
}

/* Ledger LNK-04.  `liblink_archive_extract_segment()` extracts exactly ONE
 * segment, so a member with more than one segment could not resolve its own
 * cross-segment references -- there was nothing for them to point at.  This
 * reads every segment of the member that owns `segment_num`, in file order, and
 * returns them as one OMF file, which is also what the linker's two-pass
 * INTERSEG remap needs to see. */
liblink_omf_file_t* liblink_archive_extract_member(
    liblink_archive_t *archive,
    uint16_t file_num,
    uint16_t segment_num
) {
    if (!archive || !archive->fp) {
        if (archive) set_error(archive, "Invalid archive");
        return NULL;
    }

    /* Which member owns this segment?
     *
     * Segment numbers are only unique WITHIN a member -- every member object
     * numbers its own segments from 1 -- so with more than one member the
     * segment number alone is ambiguous. The LIBDICT's `file_num` is what
     * disambiguates, and it is 1-based. A dictionary that leaves it 0 says
     * nothing, so fall back to the first member carrying that segment number,
     * which is what the single-member case wants and what the previous
     * segment-only lookup did. */
    uint16_t member = 0xFFFF;
    if (file_num > 0) {
        member = (uint16_t)(file_num - 1);
        bool exists = false;
        for (size_t i = 0; i < archive->segment_count; i++) {
            if (!archive->segments[i].is_libdict &&
                archive->segments[i].member_index == member) { exists = true; break; }
        }
        if (!exists) member = 0xFFFF;
    }
    if (member == 0xFFFF) {
        for (size_t i = 0; i < archive->segment_count; i++) {
            if (!archive->segments[i].is_libdict &&
                archive->segments[i].segment_num == segment_num) {
                member = archive->segments[i].member_index;
                break;
            }
        }
    }
    if (member == 0xFFFF) {
        set_error(archive, "Segment %u (file %u) not found in library",
                  segment_num, file_num);
        return NULL;
    }

    /* Read the member's segments back to back and parse them as one file. */
    uint32_t lo = 0, hi = 0;
    bool have = false;
    for (size_t i = 0; i < archive->segment_count; i++) {
        liblink_archive_segment_ref_t *r = &archive->segments[i];
        if (r->is_libdict || r->member_index != member) continue;
        uint32_t end = r->file_offset + r->segment_size;
        if (!have) { lo = r->file_offset; hi = end; have = true; }
        else {
            if (r->file_offset < lo) lo = r->file_offset;
            if (end > hi) hi = end;
        }
        r->is_loaded = true;
    }
    if (!have) {
        set_error(archive, "Member %u has no segments", member);
        return NULL;
    }

    size_t span = (size_t)(hi - lo);
    uint8_t *buf = malloc(span);
    if (!buf) {
        set_error(archive, "Failed to allocate member data");
        return NULL;
    }
    fseek(archive->fp, (long)lo, SEEK_SET);
    if (fread(buf, 1, span, archive->fp) != span) {
        free(buf);
        set_error(archive, "Failed to read member data");
        return NULL;
    }

    liblink_omf_file_t *omf = liblink_omf_file_read_mem(buf, span);
    free(buf);
    if (!omf) {
        set_error(archive, "Failed to parse extracted member");
        return NULL;
    }
    if (omf->has_error) {
        set_error(archive, "Error parsing member: %s", omf->error);
        liblink_omf_file_free(omf);
        return NULL;
    }
    return omf;
}

/* Ledger LNK-74.  An ORCA MakeLib library leaves every segment's SEGNUM 0,
 * so a segment is identified only by the dictionary's file offset (ORCA Linker
 * 2.0.3 seg.asm NextLibrarySeg: dicSeg).  `liblink_archive_is_orca_dict` says
 * whether the dictionary is that form. */
bool liblink_archive_is_orca_dict(liblink_archive_t *archive) {
    if (!archive || !archive->fp || archive->error) return false;
    for (size_t i = 0; i < archive->segment_count; ++i) {
        if (!archive->segments[i].is_libdict) continue;
        size_t size;
        uint8_t *body = read_libdict_body(archive, &archive->segments[i], &size);
        if (!body) return false;
        bool orca = body[0] == 0xF2;
        free(body);
        return orca;
    }
    return false;
}

/* The segment an ORCA dictionary names for `name` referenced from source file
 * `from_file`: a public entry, or one private to that file (symbol.asm
 * NeedSegment).  Returns the segment, or NULL: not named (no error), already
 * loaded (*was_loaded), or an error (liblink_archive_get_error).  A segment
 * whose name the dictionary indexes gets that name as a symbol at its ENTRY,
 * as pass1 DefineSegment does, private when its KIND says so. */
liblink_omf_file_t *liblink_archive_extract_orca_entry(liblink_archive_t *archive,
                                                       const char *name, uint16_t from_file,
                                                       uint16_t *entry_file, bool *entry_priv,
                                                       bool *was_loaded) {
    if (was_loaded) *was_loaded = false;
    if (!archive || !archive->fp || archive->error || !name) return NULL;
    for (size_t i = 0; i < archive->segment_count; ++i) {
        if (!archive->segments[i].is_libdict) continue;
        size_t size;
        uint8_t *body = read_libdict_body(archive, &archive->segments[i], &size);
        if (!body) return NULL;
        if (body[0] != 0xF2) { free(body); return NULL; }
        uint32_t offset = UINT32_MAX;
        uint16_t file = 0;
        bool priv = false;
        bool ok = parse_orca_libdict(archive, body, size, name, &offset, from_file, &file, &priv);
        free(body);
        if (!ok || offset == UINT32_MAX) return NULL;
        if (entry_file) *entry_file = file;
        if (entry_priv) *entry_priv = priv;
        for (size_t j = 0; j < archive->segment_count; ++j) {
            liblink_archive_segment_ref_t *ref = &archive->segments[j];
            if (ref->is_libdict || ref->file_offset != offset) continue;
            if (ref->is_loaded) {
                if (was_loaded) *was_loaded = true;
                return NULL;
            }
            liblink_omf_file_t *omf = extract_ref(archive, ref);
            if (!omf) return NULL;
            if (omf->segment_count != 1) {
                set_error(archive, "LIBDICT target did not parse as one segment");
                liblink_omf_file_free(omf);
                return NULL;
            }
            liblink_segment_t *seg = omf->segments[0];
            bool named = false;
            for (size_t k = 0; k < seg->symbol_count; ++k)
                if (strcmp(seg->symbols[k].name, seg->seg_name) == 0) named = true;
            if (!named && seg->seg_name[0]) {
                if (!liblink_segment_add_symbol(seg, seg->seg_name, seg->entry, true)) {
                    set_error(archive, "LIBDICT segment symbol allocation failed");
                    liblink_omf_file_free(omf);
                    return NULL;
                }
                seg->symbols[seg->symbol_count - 1].is_private = (seg->kind_attr & 0x4000) != 0;
            }
            return omf;
        }
        set_error(archive, "LIBDICT symbol has no extractable segment");
        return NULL;
    }
    return NULL;
}

liblink_omf_file_t* liblink_archive_extract_for_symbol(
    liblink_archive_t *archive,
    const char *symbol_name
) {
    const liblink_archive_symbol_t *sym = liblink_archive_find_symbol(archive, symbol_name);
    if (!sym) {
        if (archive) set_error(archive, "Symbol '%s' not found", symbol_name);
        return NULL;
    }

    /* Canonical static libraries identify one segment by absolute file offset.
     * Re-read the small validated dictionary so the public archive/symbol
     * layouts and source file IDs remain unchanged. Legacy member numbering
     * below must never interpret an ORCA source file ID as a member ordinal. */
    for (size_t i = 0; i < archive->segment_count; ++i) {
        if (!archive->segments[i].is_libdict) continue;
        size_t size;
        uint8_t *body = read_libdict_body(archive, &archive->segments[i], &size);
        if (!body) return NULL;
        if (body[0] == 0xF2) {
            uint32_t offset = UINT32_MAX;
            bool ok = parse_orca_libdict(archive, body, size, symbol_name, &offset, 0, NULL, NULL);
            free(body);
            if (!ok) return NULL;
            for (size_t j = 0; j < archive->segment_count; ++j) {
                liblink_archive_segment_ref_t *ref = &archive->segments[j];
                if (!ref->is_libdict && ref->file_offset == offset) {
                    liblink_omf_file_t *omf = extract_ref(archive, ref);
                    if (!omf) return NULL;
                    if (omf->segment_count != 1) {
                        set_error(archive, "LIBDICT target did not parse as one segment");
                        liblink_omf_file_free(omf);
                        return NULL;
                    }
                    /* ORCA pass1 DefineSegment exports the public segment
                     * name at its header ENTRY offset. Foreign leaf routines
                     * need no redundant GLOBAL record for that entry point. */
                    liblink_segment_t *seg = omf->segments[0];
                    bool named = false;
                    for (size_t k = 0; k < seg->symbol_count; ++k)
                        if (strcmp(seg->symbols[k].name, seg->seg_name) == 0)
                            named = true;
                    if (!named && seg->seg_name[0] && !(seg->kind_attr & 0x4000) &&
                        !liblink_segment_add_symbol(seg, seg->seg_name,
                                                    seg->entry, true)) {
                        set_error(archive, "LIBDICT segment symbol allocation failed");
                        liblink_omf_file_free(omf);
                        return NULL;
                    }
                    bool defines = false;
                    for (size_t k = 0; k < seg->symbol_count; ++k) {
                        liblink_omf_symbol_t *defined = &seg->symbols[k];
                        if (defined->exported &&
                            (archive->case_sensitive ? strcmp(defined->name, symbol_name) == 0 :
                             liblink_strcasecmp(defined->name, symbol_name) == 0))
                            defines = true;
                    }
                    if (!defines) {
                        set_error(archive, "LIBDICT target does not publicly define '%s'",
                                  symbol_name);
                        liblink_omf_file_free(omf);
                        return NULL;
                    }
                    return omf;
                }
            }
            set_error(archive, "LIBDICT symbol has no extractable segment");
            return NULL;
        }
        free(body);
    }

    /* Ledger LNK-04: the whole member, not one segment. */
    return liblink_archive_extract_member(archive, sym->file_num, sym->segment_num);
}

/*===========================================================================
 * Public API - Search Path Management
 *===========================================================================*/

liblink_search_paths_t* liblink_paths_create(void) {
    return calloc(1, sizeof(liblink_search_paths_t));
}

void liblink_paths_free(liblink_search_paths_t *paths) {
    if (!paths) return;

    for (size_t i = 0; i < paths->count; i++) {
        free(paths->paths[i]);
    }
    free(paths->paths);
    free(paths);
}

bool liblink_paths_add(liblink_search_paths_t *paths, const char *path) {
    if (!paths || !path) return false;

    if (paths->count >= paths->capacity) {
        size_t new_cap = paths->capacity ? paths->capacity * 2 : 8;
        char **new_paths = realloc(paths->paths, new_cap * sizeof(char*));
        if (!new_paths) return false;
        paths->paths = new_paths;
        paths->capacity = new_cap;
    }

    paths->paths[paths->count] = liblink_strdup(path);
    if (!paths->paths[paths->count]) return false;

    paths->count++;
    return true;
}

liblink_archive_t* liblink_find_library_with_error(
    liblink_search_paths_t *paths,
    const char *libname, char *error, size_t error_size
) {
    if (error && error_size) error[0] = '\0';
    if (!paths || !libname) return NULL;

    char fullpath[512];

    for (size_t i = 0; i < paths->count; i++) {
        /* Try libname.lib */
        snprintf(fullpath, sizeof(fullpath), "%s/%s.lib", paths->paths[i], libname);
        FILE *test = fopen(fullpath, "rb");
        if (test) {
            fclose(test);
            return liblink_archive_open_with_error(fullpath, error, error_size);
        }

        /* Try libname.a */
        snprintf(fullpath, sizeof(fullpath), "%s/%s.a", paths->paths[i], libname);
        test = fopen(fullpath, "rb");
        if (test) {
            fclose(test);
            return liblink_archive_open_with_error(fullpath, error, error_size);
        }

        /* Try libNAME.lib */
        snprintf(fullpath, sizeof(fullpath), "%s/lib%s.lib", paths->paths[i], libname);
        test = fopen(fullpath, "rb");
        if (test) {
            fclose(test);
            return liblink_archive_open_with_error(fullpath, error, error_size);
        }

        /* Ledger LNK-13: try the bare name last.  ProDOS has no filename
         * extensions, so every library ORCA ships is extensionless --
         * `ORCALib`, `SysLib`, `PasLib` -- and `-l ORCALib` found none of them.
         * The three suffixed forms are tried first, so a `foo.lib` still wins
         * over a `foo` in the same directory and nothing that resolved before
         * resolves differently now.
         *
         * Unlike the three above this one does NOT abandon the search when the
         * open fails: `fopen` succeeds on a DIRECTORY on POSIX, so a directory
         * named `foo` in an early search path would otherwise shadow a real
         * `foo.lib` in a later one.  Keep looking instead. */
        snprintf(fullpath, sizeof(fullpath), "%s/%s", paths->paths[i], libname);
        test = fopen(fullpath, "rb");
        if (test) {
            fclose(test);
            liblink_archive_t *bare = liblink_archive_open_with_error(fullpath,
                                                                    error, error_size);
            if (bare) return bare;
        }
    }

    return NULL;
}

liblink_archive_t* liblink_find_library(liblink_search_paths_t *paths,
                                      const char *libname) {
    return liblink_find_library_with_error(paths, libname, NULL, 0);
}

/*===========================================================================
 * Public API - Debugging
 *===========================================================================*/

void liblink_archive_set_case_sensitive(liblink_archive_t *archive,
                                        bool case_sensitive) {
    if (archive) archive->case_sensitive = case_sensitive;
}

void liblink_archive_dump(const liblink_archive_t *archive, FILE *out) {
    if (!archive) {
        fprintf(out, "NULL archive\n");
        return;
    }

    fprintf(out, "=== Library Archive: %s ===\n", archive->filename);

    if (archive->error) {
        fprintf(out, "ERROR: %s\n", archive->error);
    }

    fprintf(out, "\nSegments: %zu\n", archive->segment_count);
    for (size_t i = 0; i < archive->segment_count; i++) {
        const liblink_archive_segment_ref_t *ref = &archive->segments[i];
        fprintf(out, "  [%zu] Seg %u: '%s' @ 0x%08X (%u bytes)%s\n",
                i, ref->segment_num, ref->name, ref->file_offset,
                ref->segment_size, ref->is_loaded ? " [loaded]" : "");
    }

    fprintf(out, "\nSymbols: %zu\n", archive->symbol_count);
    liblink_archive_dump_symbols(archive, out);

    fprintf(out, "=== End Library ===\n");
}

void liblink_archive_dump_symbols(const liblink_archive_t *archive, FILE *out) {
    if (!archive) return;

    for (size_t i = 0; i < archive->symbol_count; i++) {
        const liblink_archive_symbol_t *sym = &archive->symbols[i];
        fprintf(out, "  %s%s -> seg %u\n",
                sym->is_private ? "(private) " : "",
                sym->name, sym->segment_num);
    }
}
