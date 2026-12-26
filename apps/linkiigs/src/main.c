/**
 * @file main.c
 * @brief LinkIIgs entry point and CLI handling
 *
 * LinkIIgs - 65816 Linker for Apple IIgs
 * Part of the Project Rosetta Toolchain v2.0.0
 */

/* Feature test macros for getopt_long on POSIX */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "linkiigs.h"
#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include "lib65816_opcodes.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "getopt_compat.h"
#ifdef _MSC_VER
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#endif

/* I-FLAGSCAFFOLD: shared master-plan feature-flag registry (see
 * platform/include/dialect_flags.h). This TU owns the (single-header)
 * implementation for the linkiigs target. Every flag is default-OFF and INERT —
 * parsed into the registry, consumed by NO link/emit path. */
#define DIALECT_FLAGS_IMPL
#include "dialect_flags.h"

/*===========================================================================
 * Usage and Help
 *===========================================================================*/

static void print_version(void) {
    printf("LinkIIgs %s - 65816 Linker\n", LINKIIGS_VERSION_STRING);
    printf("Part of Project Rosetta Toolchain v%s\n", ROSETTA_VERSION_STRING);
    printf("liblink v%s\n", liblink_version());
    printf("commit %s\n", ROSETTA_GIT_COMMIT);
    printf("\n");
    printf("Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>\n");
}

static void print_usage(const char *progname) {
    printf("Usage: %s [options] input1.omf [input2.omf ...]\n", progname);
    printf("\n");
    printf("Options:\n");
    printf("  -o, --output FILE     Output file (default: a.out)\n");
    printf("  -m, --map FILE        Generate map file\n");
    printf("  -g, --debug-info      Generate Grove/Rosetta debug sidecar\n");
    printf("  -L, --library PATH    Add library search path\n");
    printf("  -l, --lib NAME        Link library\n");
    printf("  -s, --strip           Strip symbol information: no GLOBAL/ENTRY/EXPR records\n");
    printf("                        (a final load file, as with --load-file)\n");
    printf("      --case-sensitive  Distinguish symbols differing only in case\n");
    printf("  -v, --verbose         Verbose output\n");
    printf("  -h, --help            Show this help message\n");
    printf("  -V, --version         Show version information\n");
    printf("\n");
    printf("Output Options:\n");
    printf("  --base ADDR           Base load address (default: 0x0000)\n");
    printf("  -t, --filetype TYPE   ProDOS file type: $hex, number, or name (S16, TOL, NDA, ...)\n");
    printf("  -at, --auxtype VALUE  ProDOS aux type ($hex or number)\n");
    printf("  --segname NAME        Output segment name when no -lseg is used\n");
    printf("                        (default: the first input segment that has data)\n");
    printf("  -lseg[:KIND] NAME     Start a load segment. KIND is $hex or names\n");
    printf("                        (code, data, init, dynamic, static, nospecial, ...)\n");
    printf("  -org ADDR             ORG of the current load segment ($hex or a number)\n");
    printf("  -apw                  APW syntax compatible OMF load file: no ExpressLoad/syms\n");
    printf("      --omf1            APW syntax compatible OMF v1 load file:\n");
    printf("                        LABLEN 10, compact relocation records, no SUPER\n");
    printf("      --orgmap FILE     Write each segment's header ORG as 'name $XXXXXX'\n");
    printf("  --format FORMAT       Output format: omf, binary, s16, expressload, tool\n");
    printf("\n");
    printf("Advanced Options:\n");
    printf("  --verify FILE        Validate a complete GS/OS OMF load file\n");
    printf("  -E, --expressload     Write ExpressLoad format (same as --format expressload)\n");
    printf("  -x, --no-expressload  MPW IIGS syntax compatible: no ExpressLoad (wins over -E)\n");
    printf("  --loadname-segments   MPW IIGS syntax compatible: one segment per LOADNAME\n");
    printf("  --mpw-library-order   MPW IIGS syntax compatible: hash-table library order\n");
    printf("  --mpw                 MPW IIGS syntax compatible ExpressLoad mode\n"
           "                        unless -x, one segment per LOADNAME, hash-table lib order\n");
    printf("  -T, --tool NUMBER     Generate tool file with specified tool number\n");
    printf("  -J, --map-json        Generate map file in JSON format\n");
    printf("  --debug-file FILE     Override debug sidecar filename\n");
    printf("  --debug-input MAP     Use MAP as INPUT=DBG or ARCHIVE::SEG=DBG sidecar mapping\n");
    printf("  --cpu TYPE            Target CPU: 6502, 65C02, 65816 (default), ext32\n");
    printf("  --gc-sections         Remove unreferenced segments (dead code elimination)\n");
    printf("  --stats               Show output file statistics\n");
    printf("  --bank-size SIZE      Set bank size in bytes (0/default: 65536 = 64KB)\n");
    printf("  --warn-bank-cross     Warn instead of error on bank crossing\n");
    printf("  --no-auto-bank-advance  Disable auto-advance to next bank for\n");
    printf("                        segments that would cross a bank boundary\n");
    printf("                        (default: enabled, ORCA syntax compatible)\n");
    printf("  --incremental         Enable incremental linking (cache-based)\n");
    printf("  --cache FILE          Incremental cache file (default: <output>.linkcache)\n");
    printf("\n");
    printf("ROM Building Options:\n");
    printf("  --rom                 Enable ROM building mode (sparse segment placement)\n");
    printf("  --rom-size SIZE       ROM size in bytes (default: auto from highest address)\n");
    printf("  --rom-fill BYTE       Fill byte for empty ROM regions (default: 0xFF)\n");
    printf("  -P, --script FILE     Linker script (SECTION name AT $BB:OOOO placement)\n");
    printf("\n");
}

/*===========================================================================
 * Main
 *===========================================================================*/

/* omfcheck: reuse liblink's OWN reader (the one linkiigs links + that the
   loader-conformance fixes landed in) to STATICALLY validate a GS/OS load file
   BEFORE it is minted+booted -- the producer-side gate for the recurring
   "self-consistent but spec-wrong" class. Zero new parser = drift-safe (one
   source of truth), unlike a bespoke checker that re-implements the format. */
/* Ledger LOOPA-02.  Every reference a load file makes to a segment of ITSELF
 * must name a segment that exists, that is not the ~ExpressLoad index, and
 * that is long enough to hold the target offset.  ExpressLoad files must also
 * agree with their own index: the header entry for body segment k carries
 * that segment's SEGNUM, and SegConversion maps original segment k to it.
 *
 * linkiigs' ExpressLoad writer once copied pre-ExpressLoad segment numbers
 * into the RelocDict, so every reference named the segment before its target;
 * GS/OS jumped into the wrong segment and --verify said PASS, because nothing
 * here resolved a reference.  A one-off numbering error that still lands
 * inside a large-enough segment cannot be seen statically -- the bounds check
 * is what catches it in practice, since the target offset rarely fits.
 * Returns nonzero on failure. */
static const liblink_segment_t *verify_find_segnum(const liblink_omf_file_t *f,
                                                   uint16_t segnum) {
    for (size_t i = 0; i < f->segment_count; i++)
        if (f->segments[i] && f->segments[i]->seg_num == segnum) return f->segments[i];
    return NULL;
}

static bool verify_is_el_index(const liblink_segment_t *s) {
    return s && strcmp(s->seg_name, "~ExpressLoad") == 0;
}

static int verify_target(const liblink_omf_file_t *f, size_t i, const char *what,
                         uint32_t at, uint16_t segnum, uint32_t offset, bool code_entry) {
    const liblink_segment_t *s = f->segments[i];
    const liblink_segment_t *t = verify_find_segnum(f, segnum);
    if (!t) {
        printf("OMFCHECK FAIL seg %zu '%s': %s at $%X names segment %u, which is "
               "not in this file\n", i, s->seg_name, what, (unsigned)at, (unsigned)segnum);
        return 1;
    }
    if (verify_is_el_index(t)) {
        printf("OMFCHECK FAIL seg %zu '%s': %s at $%X names segment %u, the "
               "~ExpressLoad index (stale pre-ExpressLoad segment number?)\n",
               i, s->seg_name, what, (unsigned)at, (unsigned)segnum);
        return 1;
    }
    uint32_t len = t->length ? t->length : (uint32_t)t->data_len;
    if (code_entry ? offset >= len : offset > len) {
        printf("OMFCHECK FAIL seg %zu '%s': %s at $%X targets segment %u '%s' +$%X, "
               "past its LENGTH $%X (wrong segment number?)\n",
               i, s->seg_name, what, (unsigned)at, (unsigned)segnum, t->seg_name,
               (unsigned)offset, (unsigned)len);
        return 1;
    }
    return 0;
}

static int verify_segment_references(const liblink_omf_file_t *f) {
    int fail = 0;
    for (size_t i = 0; i < f->segment_count; i++) {
        const liblink_segment_t *s = f->segments[i];
        if (!s) continue;
        for (size_t r = 0; r < s->interseg_count; r++) {
            const liblink_interseg_t *is = &s->intersegs[r];
            if (is->file_num > 1) continue;   /* another load file */
            fail |= verify_target(f, i, "INTERSEG", is->offset, is->seg_num,
                                  is->seg_offset, false);
        }
        /* ~JumpTable: 8-byte header, then UserID(2) FileNum(2) SegNum(2)
         * Offset(4) JSL(4) per entry, ending at FileNum == 0. */
        if ((s->kind & 0x1F) == LIBLINK_KIND_JUMPTAB && s->data) {
            for (size_t o = 8; o + 14 <= s->data_len; o += 14) {
                const uint8_t *e = s->data + o;
                uint16_t fnum = (uint16_t)(e[2] | (e[3] << 8));
                if (fnum == 0) break;
                if (fnum != 1) continue;
                uint16_t sn = (uint16_t)(e[4] | (e[5] << 8));
                uint32_t off = (uint32_t)e[6] | ((uint32_t)e[7] << 8) |
                               ((uint32_t)e[8] << 16) | ((uint32_t)e[9] << 24);
                fail |= verify_target(f, i, "~JumpTable entry", (uint32_t)o, sn, off, true);
            }
        }
    }

    /* ExpressLoad index (Loader.Equates ExpressloadSeg): RefNum(2)
     * PathnameOffset(2) SegCount(2, stored N-1), HET_Entry[N] {SegOffset(2,
     * relative to the entry) SegFlags(2) SegHandle(4)}, SegConversion[N],
     * SegHeaderEntry[N] (SEGNUM at +38). */
    if (f->segment_count > 0 && verify_is_el_index(f->segments[0])) {
        const liblink_segment_t *x = f->segments[0];
        const uint8_t *d = x->data;
        size_t dl = x->data_len;
        size_t nbody = f->segment_count - 1;
        if (!d || dl < 6) {
            printf("OMFCHECK FAIL seg 0 '~ExpressLoad': index too short\n");
            return 1;
        }
        size_t n = (size_t)(d[4] | (d[5] << 8)) + 1;
        if (n != nbody || 6 + 10 * n > dl) {
            printf("OMFCHECK FAIL seg 0 '~ExpressLoad': index lists %zu segment(s), "
                   "file has %zu\n", n, nbody);
            return 1;
        }
        for (size_t k = 0; k < n; k++) {
            const liblink_segment_t *b = f->segments[k + 1];
            size_t eoff = 6 + 8 * k;
            size_t h = eoff + (size_t)(d[eoff] | (d[eoff + 1] << 8));
            uint16_t conv = (uint16_t)(d[6 + 8 * n + 2 * k] | (d[6 + 8 * n + 2 * k + 1] << 8));
            if (h + 40 > dl) {
                printf("OMFCHECK FAIL seg 0 '~ExpressLoad': header entry %zu out of range\n", k);
                fail = 1;
                continue;
            }
            /* get_seg_base / JumpLoad index the header table at SEGNUM-2, so
             * entry k must describe SEGNUM k+2, which body segment k must be. */
            uint16_t hsn = (uint16_t)(d[h + 38] | (d[h + 39] << 8));
            if (hsn != b->seg_num || hsn != (uint16_t)(k + 2)) {
                printf("OMFCHECK FAIL seg 0 '~ExpressLoad': header entry %zu carries "
                       "SEGNUM %u; body segment '%s' is SEGNUM %u (expected %zu)\n",
                       k, (unsigned)hsn, b->seg_name, (unsigned)b->seg_num, k + 2);
                fail = 1;
            }
            /* SegConversion maps original segment k+1 to its number here; the
             * Express tool may reorder, so it need only name a body segment. */
            if (conv < 2 || conv > n + 1) {
                printf("OMFCHECK FAIL seg 0 '~ExpressLoad': SegConversion[%zu] = %u "
                       "names no body segment\n", k, (unsigned)conv);
                fail = 1;
            }
        }
    }
    return fail;
}

static int linkiigs_verify(const char *path) {
    liblink_omf_file_t *f = liblink_omf_file_read(path);
    if (!f) {
        printf("OMFCHECK FAIL: %s -- not a parseable OMF load file "
               "(header/structure invalid; GS/OS $1104 class)\n", path);
        return 1;
    }
    int fail = 0;
    if (f->has_error) {
        printf("OMFCHECK FAIL: %s -- %s\n", path,
               f->error[0] ? f->error : "incomplete or malformed OMF input");
        liblink_omf_file_free(f);
        return 1;
    }
    if (f->segment_count == 0) { printf("OMFCHECK FAIL: %s -- no segments\n", path); fail = 1; }
    for (size_t i = 0; i < f->segment_count; i++) {
        liblink_segment_t *s = f->segments[i];
        if (!s) continue;
        /* OMF version: the GS/OS loader accepts v1/v2 only. liblink's reader is
           lenient about a corrupt VERSION byte, so check it here ($1104 class). */
        if (s->version != 1 && s->version != 2) {
            printf("OMFCHECK FAIL seg %zu '%s': OMF version %u (expected 1 or 2; "
                   "GS/OS $1104 class)\n", i, s->seg_name, s->version);
            fail = 1;
        }
        /* A GS/OS LOAD file must carry NO symbol-definition (GLOBAL $E6 / ENTRY
           $F4) or external-reference (EXPR $EB) records -- the System Loader
           rejects them with $110A (exactly this session's bug class). */
        if (s->symbol_count > 0) {
            printf("OMFCHECK FAIL seg %zu '%s': %zu GLOBAL/ENTRY symbol record(s) "
                   "in a load file (GS/OS $110A class)\n", i, s->seg_name, s->symbol_count);
            fail = 1;
        }
        if (s->extern_ref_count > 0) {
            printf("OMFCHECK FAIL seg %zu '%s': %zu unresolved external reference(s) "
                   "-- link incomplete ($110A class)\n", i, s->seg_name, s->extern_ref_count);
            fail = 1;
        }
        /* The reader flags a header DISPDATA that disagrees with the body offset it
           recomputes from the SEGNAME. The reader stays robust, but the real GS/OS
           System Loader trusts the header DISPDATA and would mis-locate the body. */
        if (s->dispdata_stale) {
            printf("OMFCHECK FAIL seg %zu '%s': header DISPDATA disagrees with the "
                   "SEGNAME-derived body offset (stale DISPDATA; GS/OS $1104 class)\n",
                   i, s->seg_name);
            fail = 1;
        }
        if (s->data_len == 0 && s->reloc_count == 0 && s->interseg_count == 0)
            printf("OMFCHECK WARN seg %zu '%s': empty (no data, no relocs)\n", i, s->seg_name);
    }
    if (verify_segment_references(f)) fail = 1;
    if (!fail)
        printf("OMFCHECK PASS: %s (%zu segment(s), load-file conformant)\n",
               path, f->segment_count);
    liblink_omf_file_free(f);
    return fail ? 1 : 0;
}

/* CLI numeric fields must have the same range on LP64 and Windows LLP64.
 * Parse the complete unsigned spelling without a signed-long intermediate.
 * Base 0 retains decimal/octal/0x forms; -lseg KIND uses hexadecimal and may
 * carry ORCA's '$' prefix. A leading '+' remains supported, but whitespace,
 * negatives, empty values and trailing characters are errors. */
static bool parse_cli_uint(const char *text, unsigned radix, uint32_t minimum,
                           uint32_t maximum, const char *option, uint32_t *out) {
    const char *p = text;
    uint32_t value = 0;
    if (!p || !*p) goto invalid;
    if (radix == 16 && *p == '$') ++p;
    if (*p == '+') ++p;
    if (!*p || *p == '-') goto invalid;
    if (radix == 0) radix = *p == '0' ? 8 : 10;
    if ((radix == 8 || radix == 16) && p[0] == '0' &&
        (p[1] == 'x' || p[1] == 'X')) {
        radix = 16;
        p += 2;
    }
    if (!*p) goto invalid;
    for (; *p; ++p) {
        unsigned digit;
        if (*p >= '0' && *p <= '9') digit = (unsigned)(*p - '0');
        else if (*p >= 'a' && *p <= 'f') digit = (unsigned)(*p - 'a') + 10;
        else if (*p >= 'A' && *p <= 'F') digit = (unsigned)(*p - 'A') + 10;
        else goto invalid;
        if (digit >= radix || digit > maximum ||
            value > (maximum - digit) / radix) goto invalid;
        value = value * radix + digit;
    }
    if (value < minimum) goto invalid;
    *out = value;
    return true;
invalid:
    fprintf(stderr, "Error: Invalid %s for %s: '%s' (expected unsigned integer %u..%u)\n",
            strcmp(option, "--tool") == 0 ? "tool number" : "numeric value",
            option, text ? text : "", (unsigned)minimum, (unsigned)maximum);
    return false;
}

/* Orchard 6.1 plan defect O.  MPW LinkIIGS takes the output file type as a
 * `$`-prefixed hex number or a ProDOS file-type name, and the aux type with
 * `-at`; Apple's own make scripts use all three (`-t $BD -at 0` in
 * make.pro.fst, `-t TOL` for the tools, `-t S16 -at $DB03` for Start,
 * `-t NDA`, `-t $BB -at $0140`).  These values parse as before when given in
 * the existing C forms (decimal, 0x, leading-0 octal); `$hex` and the names
 * are additive.  Names are the ProDOS file-type abbreviations from Apple's
 * File Type Notes, case-insensitive. */
static const struct { const char *name; uint16_t type; } prodos_type_names[] = {
    {"BAD", 0x01}, {"TXT", 0x04}, {"BIN", 0x06}, {"DIR", 0x0F},
    {"ADB", 0x19}, {"AWP", 0x1A}, {"ASP", 0x1B},
    {"SRC", 0xB0}, {"OBJ", 0xB1}, {"LIB", 0xB2}, {"S16", 0xB3},
    {"RTL", 0xB4}, {"EXE", 0xB5}, {"PIF", 0xB6}, {"TIF", 0xB7},
    {"NDA", 0xB8}, {"CDA", 0xB9}, {"TOL", 0xBA}, {"DVR", 0xBB},
    {"LDF", 0xBC}, {"FST", 0xBD}, {"DOC", 0xBF},
    {"PNT", 0xC0}, {"PIC", 0xC1}, {"FON", 0xC8}, {"FND", 0xC9},
    {"ICN", 0xCA}, {"CDV", 0xC7},
    {"CMD", 0xF0}, {"OS",  0xF9}, {"P16", 0xF9}, {"INT", 0xFA},
    {"IVR", 0xFB}, {"BAS", 0xFC}, {"VAR", 0xFD}, {"REL", 0xFE},
    {"SYS", 0xFF},
};

static bool parse_mpw_uint(const char *text, uint32_t maximum, const char *option,
                           uint32_t *out) {
    if (text && text[0] == '$')
        return parse_cli_uint(text, 16, 0, maximum, option, out);
    return parse_cli_uint(text, 0, 0, maximum, option, out);
}

/* MPW LinkIIGS `-lseg:KIND`.  A `$hex` or bare hex word is the OMF KIND.
 * Otherwise KIND is a colon-separated list.  One type name sets the low
 * five bits (`code` is 0); attribute names OR into the high bits.
 * `static` sets no bit; it is the opposite of `dynamic` (Ledger LNK-39).
 * Apple's Sys.Resources Launcher, linked `-lseg:code:nospecial:static`,
 * ships with KIND $1000 (rCodeResource $07FF0001).  GSOS61-43a had read it
 * as the position-independent bit $2000, which gave $3000.
 * `dynamic` is $8000, the bit the jump-table path already honors.
 * An unknown word is an error. */
static bool parse_lseg_kind(const char *spec, uint16_t *out) {
    static const struct { const char *name; uint16_t value; bool type; } names[] = {
        {"code",       LIBLINK_KIND_CODE,      true},
        {"data",       LIBLINK_KIND_DATA,      true},
        {"jump",       LIBLINK_KIND_JUMP,      true},
        {"jumptable",  LIBLINK_KIND_JUMPTAB,   true},
        {"pathname",   LIBLINK_KIND_PATHNAME,  true},
        {"path",       LIBLINK_KIND_PATHNAME,  true},
        {"library",    LIBLINK_KIND_LIBRARY,   true},
        {"libdict",    LIBLINK_KIND_LIBDICT,   true},
        {"init",       LIBLINK_KIND_INIT,      true},
        {"dpstack",    LIBLINK_KIND_DPSTACK,   true},
        {"stack",      LIBLINK_KIND_DPSTACK,   true},
        {"dp",         LIBLINK_KIND_DPSTACK,   true},
        {"bankrel",      LIBLINK_ATTR_BANK_RELATIVE, false},
        {"bankrelative", LIBLINK_ATTR_BANK_RELATIVE, false},
        {"skip",         LIBLINK_ATTR_SKIP,          false},
        {"reload",       LIBLINK_ATTR_RELOAD,        false},
        {"absolute",     LIBLINK_ATTR_ABSOLUTE_BANK, false},
        {"absbank",      LIBLINK_ATTR_ABSOLUTE_BANK, false},
        {"nospecial",    LIBLINK_ATTR_NOSPECIAL,     false},
        {"static",       0,                          false},
        {"private",      LIBLINK_ATTR_PRIVATE,       false},
        {"dynamic",      LIBLINK_ATTR_DYNAMIC,       false},
    };
    if (!spec) { *out = 0; return true; }
    /* "-lseg:" with nothing after the colon is a malformed kind, not "no kind"
       (a bare "-lseg" never reaches here).  Audit 2026-10-24: GSOS61-43 left
       linkiigs_cli_numbers lseg-bad-0 red by accepting it. */
    if (!*spec) {
        fprintf(stderr, "Error: -lseg KIND is empty\n");
        return false;
    }
    bool all_hex = true;
    for (const char *q = spec; *q; q++)
        if (!isxdigit((unsigned char)*q)) { all_hex = false; break; }
    /* A bare hex word such as "ffff" is a KIND too (no kind name is made
       only of hex digits); before this it fell into the name lookup and was
       rejected, contradicting the comment above and linkiigs_cli_numbers. */
    if (spec[0] == '$' || (spec[0] >= '0' && spec[0] <= '9') || all_hex) {
        uint32_t value;
        if (!parse_cli_uint(spec, 16, 0, UINT16_MAX, "-lseg KIND", &value)) return false;
        *out = (uint16_t)value;
        return true;
    }
    uint16_t kind = 0;
    bool saw_type = false;
    const char *p = spec;
    while (*p) {
        char tok[32];
        size_t n = 0;
        while (p[n] && p[n] != ':') n++;
        if (n == 0 || n >= sizeof tok) {
            fprintf(stderr, "Error: unknown -lseg kind '%s'\n", spec);
            return false;
        }
        memcpy(tok, p, n);
        tok[n] = '\0';
        int hit = -1;
        for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
            if (strcasecmp(tok, names[i].name) == 0) { hit = (int)i; break; }
        }
        if (hit < 0) {
            fprintf(stderr, "Error: unknown -lseg kind '%s'\n", tok);
            return false;
        }
        if (names[hit].type) {
            if (saw_type) {
                fprintf(stderr, "Error: -lseg kind '%s' names a second segment type\n", tok);
                return false;
            }
            saw_type = true;
            kind = (uint16_t)((kind & ~0x1Fu) | names[hit].value);
        } else {
            kind = (uint16_t)(kind | names[hit].value);
        }
        p += n;
        if (*p == ':') p++;
    }
    *out = kind;
    return true;
}

/* Ledger LNK-20.  MPW LinkIIGS also takes the file type as the Mac HFS
 * OSType that holds a ProDOS type: 'p' ($70), the file type byte, then the
 * 16-bit aux type.  Twenty GS/OS make lines write it (GS.OS/Drivers/ATRam
 * `-t $70BB0203`, whose next line echoes `FileType = $BB  AuxType = $0203`;
 * Teach documents `$70505445`).  *aux_out gets the aux type and *has_aux is
 * set; any other value above $FFFF is still an error. */
static bool parse_file_type(const char *text, uint16_t *out,
                            uint32_t *aux_out, bool *has_aux) {
    /* Ledger LNK-53.  MPW's four-character OSType spelling: hex or a ProDOS
     * name, padded with blanks.  GS.OS/MakeFiles/make.p8 links P8's parts with
     * `-t "06  "` (BIN), as its SetFile line writes `-t "FF  "`.  The digits are
     * hex even when they look decimal (`"10  "` is $10).  Only a four-character
     * value is an OSType; a shorter padded number (`'1 '`) is still refused. */
    if (text && strlen(text) == 4 && text[3] == ' ') {
        char word[8];
        size_t len = strlen(text);
        while (len > 0 && text[len - 1] == ' ') len--;
        if (len == 0 || len >= sizeof(word)) {
            fprintf(stderr, "Error: Invalid file type for --filetype/-t: '%s'\n", text);
            return false;
        }
        memcpy(word, text, len);
        word[len] = '\0';
        for (size_t i = 0; i < sizeof(prodos_type_names) / sizeof(prodos_type_names[0]); i++) {
            if (strcasecmp(word, prodos_type_names[i].name) == 0) {
                *out = prodos_type_names[i].type;
                return true;
            }
        }
        if (strspn(word, "0123456789ABCDEFabcdef") == len) {
            uint32_t hex;
            if (!parse_cli_uint(word, 16, 0, 0xFF, "--filetype", &hex)) return false;
            *out = (uint16_t)hex;
            return true;
        }
        fprintf(stderr, "Error: Invalid file type for --filetype/-t: '%s'\n", text);
        return false;
    }
    if (text && ((text[0] >= 'A' && text[0] <= 'Z') || (text[0] >= 'a' && text[0] <= 'z'))) {
        for (size_t i = 0; i < sizeof(prodos_type_names) / sizeof(prodos_type_names[0]); i++) {
            if (strcasecmp(text, prodos_type_names[i].name) == 0) {
                *out = prodos_type_names[i].type;
                return true;
            }
        }
        /* Ledger LNK-22.  Not a name but all hex digits: MPW's bare hex.
         * GS.OS/SetupFiles/ATResponder links with `-t B6` and echoes
         * `FileType = $B6` on the next line.  Names win (`BAD` is $01). */
        if (strspn(text, "0123456789ABCDEFabcdef") == strlen(text)) {
            uint32_t hex;
            if (!parse_cli_uint(text, 16, 0, 0xFF, "--filetype", &hex)) return false;
            *out = (uint16_t)hex;
            return true;
        }
        fprintf(stderr, "Error: Unknown file type name for --filetype/-t: '%s' "
                "(use $hex, a number, or a ProDOS name such as S16, TOL, NDA, FST)\n",
                text);
        return false;
    }
    uint32_t value;
    if (text && text[0] == '$' && strlen(text) == 9 && text[1] == '7' && text[2] == '0' &&
        strspn(text + 1, "0123456789ABCDEFabcdef") == 8) {
        value = (uint32_t)strtoul(text + 1, NULL, 16);
        *out = (uint16_t)((value >> 16) & 0xFF);
        *aux_out = value & 0xFFFF;
        *has_aux = true;
        return true;
    }
    if (!parse_mpw_uint(text, UINT16_MAX, "--filetype", &value)) return false;
    *out = (uint16_t)value;
    return true;
}

int main(int argc, char *argv[]) {
    /* Static load-file conformance gate: `linkiigs --verify <file.s16>` reads
       the file with liblink's own reader and checks GS/OS load-file rules,
       exit 0=conformant / 1=reject. Runs BEFORE the slow mint+boot loop. */
    if (argc >= 3 && strcmp(argv[1], "--verify") == 0) return linkiigs_verify(argv[2]);

    /* Defect O: MPW LinkIIGS spells the aux type `-at VALUE`.  getopt would
     * read that as an unknown `-a` clustered with `-t`, so the exact token
     * becomes the long option before parsing.  Tokens after `--` are inputs. */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--") == 0) break;
        if (strcmp(argv[i], "-at") == 0) argv[i] = (char *)"--auxtype";
        /* `-org` would otherwise be `-o` with argument `rg`, and the address
         * would be read as an input file.  `-apw` would be an unknown `-a`. */
        if (strcmp(argv[i], "-org") == 0) argv[i] = (char *)"--lseg-org";
        if (strcmp(argv[i], "-apw") == 0) argv[i] = (char *)"--apw";
        /* Ledger LNK-21.  MPW LinkIIGS `-x` takes no value: it suppresses
         * ExpressLoad format (GSToolbox/Sys.Resources/makefile: "use the -x
         * option to suppress generation of ExpressLoad format load files").
         * As getopt's short --auxtype it swallowed the next token
         * (`-x -lseg:$1000 AppleShare`).  `-x VALUE` glued, `-at` and
         * `--auxtype` still set the aux type. */
        if (strcmp(argv[i], "-x") == 0) argv[i] = (char *)"--no-expressload";
    }

    link_options_t options = {0};
    uint32_t ostype_aux = 0;          /* LNK-20: aux type carried by -t $70TTAAAA */
    bool have_ostype_aux = false;
    bool aux_explicit = false;        /* -at / --auxtype given: it wins */
    bool file_type_explicit = false;  /* -t given (ROS-3: a load type implies --load-file) */
    bool no_expressload = false;      /* LNK-21: MPW -x */
    bool mpw_mode = false;            /* LNK-77: --mpw */
    bool format_chosen = false;       /* LNK-77: --format, -E, -apw, --omf1, -T */
    options.generate_map = false;
    options.emit_debug_info = false;
    options.verbose = false;
    options.strip_symbols = false;
    options.case_sensitive = false;  /* LNK-13: as asmiigs defaults */
    options.incremental = false;
    options.incremental_cache = NULL;
    options.base_address = 0x0000;
    options.file_type = 0xB3;  /* S16 */
    options.aux_type = 0x0000;
    options.output_segname = "~LINKED";
    options.output_format = LINK_OUTPUT_OMF;
    options.use_expressload = false;
    options.tool_number = 0;
    options.map_json = false;
    options.gc_sections = false;
    options.show_stats = false;
    options.bank_size = 0x10000;   /* Default 64KB bank size */
    options.warn_bank_cross = false;
    options.auto_bank_advance = true;  /* Default ON — matches ORCA-Link / shipped GS/OS-Link */
    options.cpu_target = CPU_65816;  /* Default to 65816 for IIgs */
    options.rom_mode = false;
    options.rom_size = 0;           /* 0 = auto-size from highest address */
    options.rom_fill = 0xFF;        /* Default fill byte for ROM gaps */

    /* Storage for input files, library paths, and library names */
    const char *input_files[256];
    int input_count = 0;
    const char *library_paths[64];
    int libpath_count = 0;
    const char *libraries[64];
    int lib_count = 0;
    const char *debug_inputs[128];
    int debug_input_count = 0;

    static struct option long_options[] = {
        {"output",   required_argument, 0, 'o'},
        {"map",      required_argument, 0, 'm'},
        {"debug-info", no_argument,     0, 'g'},
        {"library",  required_argument, 0, 'L'},
        {"lib",      required_argument, 0, 'l'},
        {"strip",    no_argument,       0, 's'},
        {"verbose",  no_argument,       0, 'v'},
        {"help",     no_argument,       0, 'h'},
        {"version",  no_argument,       0, 'V'},
        {"base",        required_argument, 0, 'b'},
        {"filetype",    required_argument, 0, 't'},
        {"auxtype",     required_argument, 0, 'x'},
        {"format",      required_argument, 0, 'f'},
        {"segname",     required_argument, 0, 'N'},
        {"expressload", no_argument,       0, 'E'},
        {"tool",        required_argument, 0, 'T'},
        {"map-json",    no_argument,       0, 'J'},
        {"debug-file",  required_argument, 0, 260},
        {"debug-input", required_argument, 0, 261},
        {"gc-sections",     no_argument,       0, 'G'},
        {"stats",           no_argument,       0, 'S'},
        {"bank-size",       required_argument, 0, 'B'},
        {"warn-bank-cross", no_argument,       0, 'W'},
        {"no-auto-bank-advance", no_argument,  0, 280},
        /* Emit a final GS/OS LOAD file: no GLOBAL $E6 / ENTRY $F4 / EXPR $EB
           symbol records in the body. Only --format s16 set liblink's
           is_load_file, so every other final link (a IIgs FST, a driver, a
           plain OMF executable) shipped symbol records the System Loader
           rejects with $110A. Opt-in rather than automatic, because the same
           OMF path also produces RELINKABLE objects, which must keep their
           symbols; making it implicit would silently strip those. */
        {"load-file",       no_argument,       0, 281},
        {"incremental",     no_argument,       0, 'I'},
        {"cache",           required_argument, 0, 'K'},
        {"cpu",             required_argument, 0, 'C'},
        {"rom",             no_argument,       0, 'R'},
        {"rom-size",        required_argument, 0, 'Z'},
        {"rom-fill",        required_argument, 0, 'F'},
        {"script",          required_argument, 0, 'P'},
        /* Ledger LNK-13: mirrors asmiigs's -c / `CASE ON`.  Needed to link
         * ORCA's C library, which ships `_Exit` and `_exit` separately. */
        {"case-sensitive",  no_argument,       0, 282},
        /* MPW LinkIIGS: `-org ADDR` is the origin of the current load segment
         * (rewritten from `-org` above).  `-apw` is an OMF load file. */
        {"lseg-org",        required_argument, 0, 283},
        {"apw",             no_argument,       0, 284},
        {"no-expressload",  no_argument,       0, 286},   /* LNK-21: MPW -x */
        {"loadname-segments", no_argument,     0, 287},   /* LNK-38 */
        {"mpw-library-order", no_argument,     0, 288},   /* LNK-41 */
        {"omf1",            no_argument,       0, 289},   /* LNK-70 */
        {"mpw",             no_argument,       0, 290},   /* LNK-77 */
        /* GSOS61-49: origins MakeBinIIGS adds, taken from the header ORG. */
        {"orgmap",          required_argument, 0, 285},
        /* I-FLAGSCAFFOLD master-plan flags (default-OFF, INERT scaffold). Code
         * 270 funnels each through dialect_flags_set() keyed on its long name.
         * The link-half consumer of FLAG_SUPER_INTERSEG/FLAG_EXPRESS_* is
         * F-BYTEID; until then these only set registry bits. */
        {"dialect-orca",      no_argument,       0, 270},
        {"super-interseg",    no_argument,       0, 270},
        {"wide-reloc",        no_argument,       0, 270},
        {"strict-emit",       no_argument,       0, 270},
        {"ingest-report",     no_argument,       0, 270},
        {"tool-emit",         no_argument,       0, 270},
        {"bind-pipe",         required_argument, 0, 270},
        {"bind-bang",         required_argument, 0, 270},
        {"bind-colon",        required_argument, 0, 270},
        {0, 0, 0, 0}
    };

    /* I-FLAGSCAFFOLD registry instance: OFF baseline + env value-gates. */
    dialect_flags_t dflags;
    dialect_flags_init(&dflags);
    dialect_flags_apply_env(&dflags);

    int opt;
    int option_index = 0;

    /* ORCA-Link -lseg / obj(SYMS) descriptors, filled IN ORDER during the getopt
     * loop (the leading '-' in the optstring makes getopt return each non-option
     * argument in place as code 1, so -lseg directives and their objects stay
     * interleaved correctly instead of being permuted apart). */
    static link_lseg_desc_t  load_segs[64];
    static link_input_desc_t input_descs[256];
    static const char       *sel_pool[8192];
    int load_seg_count = 0, input_desc_count = 0, sel_pool_n = 0, current_lseg = -1;
    uint32_t pending_org = 0;           /* LNK-63: a later -org, for the next input */
    bool pending_org_set = false;

    bool options_finished = false;
    for (;;) {
        if (!options_finished) {
            opt = getopt_long(argc, argv, "-o:m:gL:l:svhVb:t:x:f:N:ET:JGSB:WIK:P:", long_options, &option_index);
            if (opt == -1) options_finished = true;
        }
        if (options_finished) {
            /* getopt leaves tokens after '--' in argv. Send them through the
             * same object/selector parser as in-order operands, and never
             * interpret their leading dashes as options again. */
            if (optind >= argc) break;
            optarg = argv[optind++];
            opt = 1;
        }
        switch (opt) {
            case 'o':
                options.output_file = optarg;
                break;
            case 'm':
                options.map_file = optarg;
                options.generate_map = true;
                break;
            case 'g':
                options.emit_debug_info = true;
                break;
            case 'L':
                if (libpath_count < 64) {
                    library_paths[libpath_count++] = optarg;
                }
                break;
            case 'l':
                /* `-lseg[:$KIND] name` — ORCA-Link output load-segment directive.
                 * getopt parses "-lseg" as -l with optarg "seg" (or "seg:$3000");
                 * distinguish it from a real `-lNAME` library. The next argv token
                 * is the segment NAME. */
                if (optarg && strncmp(optarg, "seg", 3) == 0 &&
                    (optarg[3] == '\0' || optarg[3] == ':')) {
                    uint16_t kind = 0;
                    if (optarg[3] == ':') {
                        if (!parse_lseg_kind(optarg + 4, &kind)) return 1;
                    }
                    if (optind >= argc) {
                        fprintf(stderr, "Error: -lseg requires a segment name\n");
                        return 1;
                    }
                    if (load_seg_count < 64) {
                        load_segs[load_seg_count].name = argv[optind++];
                        load_segs[load_seg_count].kind = kind;
                        load_segs[load_seg_count].kind_set = (optarg[3] == ':');
                        load_segs[load_seg_count].org = 0;
                        load_segs[load_seg_count].org_set = false;
                        current_lseg = load_seg_count++;
                    }
                } else if (lib_count < 64) {
                    /* Handle -lname: add library to search list */
                    libraries[lib_count++] = optarg;
                }
                break;
            case 1: {
                /* In-order non-option argument = an input object, optionally with an
                 * `obj(SYM1,SYM2,...)` segment selector list. Modifies optarg (which
                 * points into argv) in place to split the path from the selectors. */
                char *tok = optarg;
                const char **selectors = NULL; int selector_count = 0;
                /* Ledger LNK-62.  The selector list is a final `(...)`: the
                 * token ends in `)` and no path separator follows the `(`.  A
                 * `(` earlier in the path is part of a directory name: the
                 * 1989 SCSI.Manager.Make links :Mgr.Obj:'SCSIM.Header.obj'
                 * from GS.OS/SupervisoryDrivers/SCSI.Manager(1meg), and the
                 * path was cut at `SCSI.Manager`. */
                char *paren = strrchr(tok, '(');
                size_t tok_len = strlen(tok);
                if (paren && (tok_len == 0 || tok[tok_len - 1] != ')' ||
                              strpbrk(paren, "/\\:") != NULL))
                    paren = NULL;
                if (paren) {
                    *paren = '\0';
                    char *s = paren + 1, *close = strchr(s, ')');
                    if (close) *close = '\0';
                    int sel_start = sel_pool_n;
                    char *p = s;
                    while (*p) {
                        char *comma = strchr(p, ',');
                        if (comma) *comma = '\0';
                        while (*p == ' ' || *p == '\t') p++;
                        if (*p != '\0' && sel_pool_n < 8192) { sel_pool[sel_pool_n++] = p; selector_count++; }
                        if (!comma) break;
                        p = comma + 1;
                    }
                    if (selector_count > 0) selectors = &sel_pool[sel_start];
                }
                if (input_desc_count < 256) {
                    input_descs[input_desc_count].path = tok;
                    input_descs[input_desc_count].load_seg_index = current_lseg;   /* -1: before any -lseg (LNK-37) */
                    input_descs[input_desc_count].selectors = selectors;
                    input_descs[input_desc_count].selector_count = selector_count;
                    input_descs[input_desc_count].org = pending_org;
                    input_descs[input_desc_count].org_set = pending_org_set;
                    pending_org_set = false;
                    input_desc_count++;
                }
                if (input_count < 256) input_files[input_count++] = tok;
                break;
            }
            case 's':
                options.strip_symbols = true;
                break;
            case 'v':
                options.verbose = true;
                break;
            case 'h':
                print_usage(argv[0]);
                return 0;
            case 'V':
                print_version();
                return 0;
            case 'b':
                if (!parse_cli_uint(optarg, 0, 0, UINT32_MAX, "--base",
                                    &options.base_address)) return 1;
                break;
            case 't':
                if (!parse_file_type(optarg, &options.file_type,
                                     &ostype_aux, &have_ostype_aux)) return 1;
                file_type_explicit = true;
                break;
            case 'x':
                if (!parse_mpw_uint(optarg, UINT32_MAX, "--auxtype",
                                    &options.aux_type)) return 1;
                aux_explicit = true;
                break;
            case 'f':
                format_chosen = true;
                if (strcmp(optarg, "omf") == 0) {
                    options.output_format = LINK_OUTPUT_OMF;
                } else if (strcmp(optarg, "binary") == 0) {
                    options.output_format = LINK_OUTPUT_BINARY;
                } else if (strcmp(optarg, "s16") == 0) {
                    options.output_format = LINK_OUTPUT_S16;
                } else if (strcmp(optarg, "expressload") == 0) {
                    options.output_format = LINK_OUTPUT_EXPRESSLOAD;
                    options.use_expressload = true;
                } else if (strcmp(optarg, "tool") == 0) {
                    options.output_format = LINK_OUTPUT_TOOL;
                } else if (strcmp(optarg, "iix") == 0) {
                    options.output_format = LINK_OUTPUT_IIX;
                } else {
                    fprintf(stderr, "Error: Unknown output format '%s'\n", optarg);
                    return 1;
                }
                break;
            case 'N':
                options.output_segname = optarg;
                options.output_segname_set = true;
                break;
            case 283: { /* -org / --lseg-org */
                uint32_t org = 0;
                if (!parse_mpw_uint(optarg, UINT32_MAX, "-org", &org)) return 1;
                if (current_lseg >= 0) {
                    link_lseg_desc_t *desc = &load_segs[current_lseg];
                    if (desc->org_set && desc->org != org) {
                        fprintf(stderr,
                                "Error: -org $%X conflicts with -org $%X on load segment '%s'\n",
                                (unsigned)org, (unsigned)desc->org,
                                desc->name ? desc->name : "");
                        return 1;
                    }
                    desc->org = org;
                    desc->org_set = true;
                } else if (options.default_org_set && input_desc_count > 0) {
                    /* Ledger LNK-63.  A later -org, after inputs, places the
                     * input that follows it: GSFirmware/Monitor/Monitor.make
                     * links `-org $FF7600 monitor.obj(MONITOR) -org $FFFFFE
                     * monitor.obj(LASTWORD)`.  The link checks that the input
                     * lands there. */
                    if (pending_org_set) {
                        fprintf(stderr, "Error: -org $%X follows -org $%X with no input between\n",
                                (unsigned)org, (unsigned)pending_org);
                        return 1;
                    }
                    pending_org = org;
                    pending_org_set = true;
                } else if (options.default_org_set && options.default_org != org) {
                    fprintf(stderr, "Error: -org $%X conflicts with -org $%X\n",
                            (unsigned)org, (unsigned)options.default_org);
                    return 1;
                } else {
                    options.default_org = org;
                    options.default_org_set = true;
                }
                break;
            }
            case 284: /* -apw: APW OMF load file, not ExpressLoad */
                format_chosen = true;
                options.output_format = LINK_OUTPUT_OMF;
                options.use_expressload = false;
                options.load_file = true;
                break;
            case 289: /* LNK-70: APW 1.0 load file, OMF version 1 */
                format_chosen = true;
                options.output_format = LINK_OUTPUT_OMF;
                options.use_expressload = false;
                options.load_file = true;
                options.omf1 = true;
                break;
            case 290: /* LNK-77: MPW LinkIIGS mode */
                mpw_mode = true;
                options.load_file = true;
                options.loadname_segments = true;
                options.mpw_library_order = true;
                break;
            case 288: /* LNK-41: MPW LinkIIGS library pull order */
                options.mpw_library_order = true;
                break;
            case 287: /* LNK-38: MPW LinkIIGS, one load segment per LOADNAME */
                options.loadname_segments = true;
                break;
            case 286: /* -x / --no-expressload: applied after parsing, so it wins over -E */
                no_expressload = true;
                break;
            case 285: /* --orgmap: segment name and header ORG, including 0 */
                options.orgmap_file = optarg;
                break;
            case 'E':
                /* Ledger LNK-06: `-E` set a flag nothing read -- a link with and
                 * without it was byte-identical -- while `--help` advertised
                 * "Generate ExpressLoad header".  It selects the format now, so
                 * the help text is true. */
                options.use_expressload = true;
                options.output_format = LINK_OUTPUT_EXPRESSLOAD;
                format_chosen = true;
                break;
            case 'T':
                format_chosen = true;
                options.output_format = LINK_OUTPUT_TOOL;
                {
                    uint32_t value;
                    if (!parse_cli_uint(optarg, 0, 1, UINT8_MAX, "--tool", &value)) return 1;
                    options.tool_number = (uint16_t)value;
                }
                break;
            case 'J':
                options.map_json = true;
                break;
            case 260:
                options.emit_debug_info = true;
                options.debug_info_file = optarg;
                break;
            case 261:
                options.emit_debug_info = true;
                if (debug_input_count < 128) {
                    debug_inputs[debug_input_count++] = optarg;
                } else {
                    fprintf(stderr, "Error: Too many debug input mappings\n");
                    return 1;
                }
                break;
            case 'G':
                options.gc_sections = true;
                break;
            case 'S':
                options.show_stats = true;
                break;
            case 'B':
                if (!parse_cli_uint(optarg, 0, 0, UINT32_MAX, "--bank-size",
                                    &options.bank_size)) return 1;
                if (options.bank_size == 0) {
                    options.bank_size = 0x10000;  /* Preserve explicit zero's default alias. */
                }
                break;
            case 'W':
                options.warn_bank_cross = true;
                break;
            case 280:  /* --no-auto-bank-advance */
                options.auto_bank_advance = false;
                break;
            case 281:  /* --load-file */
                options.load_file = true;
                break;
            case 282:  /* --case-sensitive (LNK-13) */
                options.case_sensitive = true;
                break;
            case 'I':
                options.incremental = true;
                break;
            case 'K':
                options.incremental_cache = optarg;
                break;
            case 'C': {
                cpu_target_t target = lib65816_parse_cpu(optarg);
                if (target == 0) {
                    fprintf(stderr, "Error: Unknown CPU target '%s'\n", optarg);
                    fprintf(stderr, "Valid targets: 6502, 65C02, 65816, ext32\n");
                    return 1;
                }
                options.cpu_target = target;
                break;
            }
            case 'R':
                options.rom_mode = true;
                options.warn_bank_cross = true;  /* Implied for ROM mode */
                break;
            case 'Z':
                if (!parse_cli_uint(optarg, 0, 0, UINT32_MAX, "--rom-size",
                                    &options.rom_size)) return 1;
                break;
            case 'F':
                {
                    uint32_t value;
                    if (!parse_cli_uint(optarg, 0, 0, UINT8_MAX, "--rom-fill", &value)) return 1;
                    options.rom_fill = (uint8_t)value;
                }
                break;
            case 'P':
                options.script_file = optarg;
                break;
            case 270:  /* I-FLAGSCAFFOLD master-plan flag (INERT scaffold) */
                dialect_flags_set(&dflags, long_options[option_index].name, optarg);
                /* These flags are parsed into the dialect registry but are NOT
                 * yet consumed by the link path (the F-BYTEID consumer of
                 * --super-interseg / --wide-reloc / --honor-org et al. has not
                 * landed). Warn LOUDLY so a user relying on one is not silently
                 * misled into thinking it changed the output. */
                fprintf(stderr,
                        "warning: --%s is not yet implemented (accepted but has no effect)\n",
                        long_options[option_index].name);
                break;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }
    /* INERT in Phase 0: the registry is parsed but unconsumed by the link path. */
    (void)dflags;

    /* Input files + -lseg/obj(SYMS) descriptors were collected IN ORDER above
     * (getopt in-order mode: case 1 = object, case 'l' = -lseg directive). */
    (void)sel_pool_n;

    /* `-org` before any `-lseg` is the origin of the single output segment
     * (make.p8's `linkiigs file.obj -org $d742`).  A later `-lseg` would
     * silently drop that address, so refuse the mix.  The script form is
     * `-lseg NAME -org $ADDR`. */
    if (pending_org_set) {              /* LNK-63 */
        fprintf(stderr, "Error: -org $%X names no input after it\n", (unsigned)pending_org);
        return 1;
    }
    if (options.default_org_set && load_seg_count > 0) {
        fprintf(stderr, "Error: -org was given before any -lseg; "
                "place -org after the -lseg name it belongs to\n");
        return 1;
    }

    /* Ledger LNK-37.  MPW LinkIIGS: objects named before the first -lseg form
     * their own static load segment `main`, ahead of the named ones (the
     * ControlMgr makefile; Apple's TOOL016 has main, StatText, ~JumpTable,
     * Pics).  With no -lseg at all they are the single output segment. */
    {
        bool pre = false;
        for (int i = 0; i < input_desc_count; i++)
            if (input_descs[i].load_seg_index < 0) pre = true;
        if (pre && load_seg_count > 0) {
            if (load_seg_count >= 64) {
                fprintf(stderr, "Error: too many -lseg segments\n");
                return 1;
            }
            memmove(&load_segs[1], &load_segs[0], sizeof(load_segs[0]) * (size_t)load_seg_count);
            load_segs[0].name = "main";
            load_segs[0].kind = 0;
            load_segs[0].kind_set = false;
            load_segs[0].org = 0;
            load_segs[0].org_set = false;
            load_seg_count++;
            for (int i = 0; i < input_desc_count; i++)
                input_descs[i].load_seg_index++;
        } else {
            for (int i = 0; i < input_desc_count; i++)
                if (input_descs[i].load_seg_index < 0) input_descs[i].load_seg_index = 0;
        }
    }

    if (input_count == 0) {
        fprintf(stderr, "Error: No input files specified\n");
        print_usage(argv[0]);
        return 1;
    }

    /* Tool output requires a valid tool number. `-T <n>` validates it in-line,
     * but `--format tool` selects LINK_OUTPUT_TOOL without touching tool_number,
     * leaving it at its 0 default — the exact value `-T 0` explicitly rejects.
     * Validate once here so both paths fail loudly instead of silently writing a
     * tool file with tool number 0. (liblink caps the range at 0-255.) */
    
    if (have_ostype_aux && !aux_explicit)
        options.aux_type = ostype_aux;
    /* ROS-3 (2026-12-16).  Asking for a GS/OS load-file type ($B3 S16 through
     * $BD FST: S16, RTL, EXE, PIF, TIF, NDA, CDA, TOL, DVR, LDF, FST) is asking
     * for a file the System Loader will run, so it gets the load-file form: no
     * GLOBAL/ENTRY/EXPR records.  Before this, `-t $B3` without --load-file
     * wrote a relinkable OMF with 22 GLOBAL records, and GS/OS refused to launch
     * it with $110A (idBadRecordErr) on a cold boot of the hardware-proof disk.
     * A link with no -t keeps the relinkable default described below; $B1 OBJ
     * and $B2 LIB stay relinkable. */
    if (file_type_explicit && options.file_type >= 0xB3 && options.file_type <= 0xBD &&
        options.output_format == LINK_OUTPUT_OMF && !options.rom_mode)
        options.load_file = true;
    if (no_expressload) {
        options.use_expressload = false;
        if (options.output_format == LINK_OUTPUT_EXPRESSLOAD)
            options.output_format = LINK_OUTPUT_OMF;
    } else if (mpw_mode && !format_chosen && !options.rom_mode &&
               options.output_format == LINK_OUTPUT_OMF) {
        /* Ledger LNK-77.  MPW LinkIIGS writes ExpressLoad unless told -x
         * (MPWIIGS.Help, LinkIIGS: "-x  # output Load File will not be in
         * ExpressLoad format"; Apple's Applesoft.rel and Installer.Load, linked
         * with no -x, start with ~ExpressLoad).  Under --mpw that is the
         * default; -apw, --omf1, --format and -T keep the form they name.
         * A link without --mpw stays relinkable OMF: that is Rosetta's own
         * contract, which the simulator, the value harness and dozens of
         * byte-level gates depend on. */
        options.use_expressload = true;
        options.output_format = LINK_OUTPUT_EXPRESSLOAD;
    }
    /* Ledger LNK-70.  --omf1 is one output form; another format or ExpressLoad
     * given with it would silently win or lose, so the pair is refused. */
    if (options.omf1 && (options.output_format != LINK_OUTPUT_OMF || options.use_expressload)) {
        fprintf(stderr, "linkiigs: --omf1 writes an OMF version 1 load file; it cannot be "
                        "combined with ExpressLoad (-E) or another --format\n");
        return 1;
    }

    /* COMP-03: tool output defaults to ProDOS $BA / auxtype $0000.  Apple File
     * Type Notes assign $BA to Tool files and $B8 to NDAs, and stock TOOL files
     * are BA/0000; the tool number lives in the TOOLnnn filename (recorded in
     * the sidecar's tool_number line).  User --filetype/--auxtype still win
     * when filetype is no longer the S16 default. */
    if (options.output_format == LINK_OUTPUT_TOOL) {
        if (options.file_type == 0xB3) {
            options.file_type = 0xBA;
            options.aux_type = 0x0000;
        }
    }
if (options.output_format == LINK_OUTPUT_TOOL) {
        if (options.tool_number == 0) {
            fprintf(stderr, "Error: Tool output requires a non-zero tool number "
                            "(use -T <num>)\n");
            return 1;
        }
        if (options.tool_number > 255) {
            fprintf(stderr, "Error: Invalid tool number %u (must be 1-255)\n",
                    (unsigned)options.tool_number);
            return 1;
        }
    }

    options.input_files = input_files;
    options.input_file_count = input_count;
    options.load_segs = load_segs;
    options.load_seg_count = load_seg_count;
    options.input_descs = input_descs;
    options.input_desc_count = input_desc_count;
    options.debug_inputs = debug_inputs;
    options.debug_input_count = debug_input_count;
    options.library_paths = library_paths;
    options.library_path_count = libpath_count;
    options.libraries = libraries;
    options.library_count = lib_count;

    if (!options.output_file) {
        options.output_file = "a.out";
    }

    char default_debug[1024];
    if (options.emit_debug_info && !options.debug_info_file) {
        const char *dot = strrchr(options.output_file, '.');
        if (dot) {
            size_t base_len = (size_t)(dot - options.output_file);
            if (base_len >= sizeof(default_debug) - 5) {
                base_len = sizeof(default_debug) - 5;
            }
            memcpy(default_debug, options.output_file, base_len);
            strcpy(default_debug + base_len, ".dbg");
        } else {
            snprintf(default_debug, sizeof(default_debug), "%s.dbg", options.output_file);
        }
        options.debug_info_file = default_debug;
    }

    char *cache_alloc = NULL;
    if (options.incremental && !options.incremental_cache && options.output_file) {
        size_t len = strlen(options.output_file) + 10; /* ".linkcache" */
        cache_alloc = (char*)malloc(len + 1);
        if (cache_alloc) {
            snprintf(cache_alloc, len + 1, "%s.linkcache", options.output_file);
            options.incremental_cache = cache_alloc;
        }
    }

    if (options.verbose) {
        print_version();
        printf("Output: %s\n", options.output_file);
        if (options.output_segname) {
            printf("Output Segment: %s\n", options.output_segname);
        }
        if (options.emit_debug_info && options.debug_info_file) {
            printf("Debug: %s\n", options.debug_info_file);
        }
        if (options.incremental && options.incremental_cache) {
            printf("Incremental cache: %s\n", options.incremental_cache);
        }
        printf("Inputs: %d file(s)\n", input_count);
        for (int i = 0; i < input_count; i++) {
            printf("  - %s\n", input_files[i]);
        }
        if (lib_count > 0) {
            printf("Libraries: %d\n", lib_count);
            for (int i = 0; i < lib_count; i++) {
                printf("  - %s\n", libraries[i]);
            }
        }
        printf("\n");
    }

    /* Initialize library */
    liblink_init();

    /* Create linker context */
    link_context_t *ctx = link_create(&options);
    if (!ctx) {
        fprintf(stderr, "Error: Failed to create linker context\n");
        liblink_shutdown();
        return 1;
    }

    /* Link */
    int result = link_execute(ctx);

    /* Report results */
    int errors = link_get_error_count(ctx);
    int warnings = link_get_warning_count(ctx);

    if (errors > 0 || warnings > 0 || options.verbose) {
        printf("\n");
        printf("Link %s: %d error(s), %d warning(s)\n",
               result == 0 ? "complete" : "failed",
               errors, warnings);
    }

    link_free(ctx);
    liblink_shutdown();
    if (cache_alloc) {
        free(cache_alloc);
    }

    /* Normalize to a clean 0/1. link_execute() returns -1 on failure, which
     * wraps to a platform-dependent byte (255/127) that build scripts testing
     * `== 1` would miss. A predictable exit code is the point of the
     * unresolved-symbol fix. */
    return result == 0 ? 0 : 1;
}
