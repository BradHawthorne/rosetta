/*
 * test_encoder.c - byte-exact validation of the typed-template encoder.
 *
 * Proves the keystone: a `type NAME {fieldspec}` template parsed by reziigs
 * drives a per-field encoder that emits each field at its CORRECT width
 * (vs the old type-blind 2-bytes-per-number heuristic / brace-skip).
 *
 * Reference bytes are hand-computed from the field widths in
 * apps/reziigs/includes/TypesIIGS.r (Apple 1988-1992), little-endian per the
 * IIgs resource format.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "rez.h"

bool rez_parse(rez_file_t *rf, const char *source, size_t length,
               const rez_options_t *options);

static int tests_passed = 0;
static int tests_failed = 0;

#define RUN_TEST(name) do { \
    printf("  %-50s ", #name); \
    test_##name(); \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf("FAIL at line %d: %s\n", __LINE__, #cond); \
        tests_failed++; \
        return; \
    } \
} while(0)

#define PASS() do { printf("PASS\n"); tests_passed++; } while(0)

static const rez_options_t OPTS = {
    .include_paths = NULL, .include_count = 0,
    .verbose = false, .debug = false, .output_format = "resource"
};

/* Ledger REZ-14a.  A IIGS resource type is a number (REZ-04): the
 * fixtures' made-up type names are #defined here, as Types.rez defines
 * Apple's.  Apple's canonical names (rMenuItem, rPString ...) need none. */
static bool parse_src(rez_file_t *rf, const char *src) {
    static const char pre[] =
        "#define rTinyHdr $8100\n"
        "#define rGeom $8101\n"
        "#define rFillT $8102\n"
        "#define rVer $8103\n"
        "#define rJust $8104\n"
        "#define rMsg $8105\n"
        "#define rToolRecs $8106\n"
        "#define rCtlComplex $8107\n"
        "#define rOmitted $8108\n"
        "#define rExpr $8109\n"
        "#define rBad $810A\n"
        ;
    size_t n = strlen(pre) + strlen(src) + 1;
    char *buf = (char *)malloc(n);
    if (!buf) return false;
    snprintf(buf, n, "%s%s", pre, src);
    bool ok = rez_parse(rf, buf, strlen(buf), &OPTS);
    free(buf);
    return ok;
}

static void dump_hex(const uint8_t *d, size_t n) {
    for (size_t i = 0; i < n; i++) printf("%02X ", d[i]);
    printf("\n");
}

/* Assert resource[0].data == expected[explen]. */
static bool data_eq(rez_file_t *rf, const uint8_t *exp, size_t explen) {
    if (rf->count != 1) { printf("[count=%zu] ", rf->count); return false; }
    rez_resource_t *r = &rf->resources[0];
    if (r->data_size != explen) {
        printf("\n    size got=%zu want=%zu\n    got:  ", r->data_size, explen);
        dump_hex(r->data, r->data_size);
        printf("    want: "); dump_hex(exp, explen);
        return false;
    }
    if (memcmp(r->data, exp, explen) != 0) {
        printf("\n    got:  "); dump_hex(r->data, r->data_size);
        printf("    want: "); dump_hex(exp, explen);
        return false;
    }
    return true;
}

/*=== rMenuItem: integer(2) integer(2) char(1) char(1) integer(2) integer(2)
      longint(4) = 14 bytes fixed. ===*/
static void test_rMenuItem_byte_exact(void) {
    const char *src =
        "type rMenuItem {\n"
        "  integer = 0;\n"        /* version */
        "  integer;\n"           /* item ID */
        "  char;\n"              /* item char */
        "  char;\n"              /* alt char */
        "  integer;\n"           /* item check */
        "  integer;\n"           /* flags */
        "  longint;\n"           /* titleref */
        "};\n"
        "resource rMenuItem(1) {\n"
        /* REZ-14a: `integer = 0` is a constant field; Rez takes no value for
         * it from the body (TypesIIGS.r resources never give one). */
        "  0x0100, 0x41, 0x00, 0x0000, 0x8000, 0x12345678\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = {
        0x00,0x00,        /* version 0 */
        0x00,0x01,        /* item ID 0x0100 LE */
        0x41,             /* item char 'A' */
        0x00,             /* alt char */
        0x00,0x00,        /* item check */
        0x00,0x80,        /* flags 0x8000 LE */
        0x78,0x56,0x34,0x12 /* titleref 0x12345678 LE */
    };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== Defaulted field semantics (matches ORCA Rez + the GS/OS corpus):
      a defaulted field takes the body's value when present, and falls back
      to the template DEFAULT when the body omits it (trailing omission).
      Here the body supplies the leading longint but omits the trailing
      defaulted word, so the encoder emits the default 0x50. ===*/
static void test_default_field_emitted(void) {
    const char *src =
        "type rTinyHdr {\n"
        "  longint;\n"          /* body supplies this */
        "  integer = 0x50;\n"   /* body omits -> emit default */
        "};\n"
        "resource rTinyHdr(1) {\n"
        "  0x0A0B0C0D\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = { 0x0D,0x0C,0x0B,0x0A, 0x50,0x00 };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== point (4) + rect (8): body supplies brace groups. ===*/
static void test_point_rect(void) {
    const char *src =
        "type rGeom {\n"
        "  point;\n"
        "  rect;\n"
        "};\n"
        "resource rGeom(1) {\n"
        "  {0x0102, 0x0304},\n"               /* point v,h */
        "  {0x1112, 0x1314, 0x1516, 0x1718}\n" /* rect t,l,b,r */
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = {
        0x02,0x01, 0x04,0x03,                      /* point */
        0x12,0x11, 0x14,0x13, 0x16,0x15, 0x18,0x17 /* rect */
    };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== fill long[3] = 12 zero bytes between two words. ===*/
static void test_fill_zero_run(void) {
    const char *src =
        "type rFillT {\n"
        "  integer;\n"
        "  fill long[3];\n"
        "  integer;\n"
        "};\n"
        "resource rFillT(1) {\n"
        "  0xAABB, 0xCCDD\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = {
        0xBB,0xAA,
        0,0,0,0, 0,0,0,0, 0,0,0,0,
        0xDD,0xCC
    };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== pstring[8]: length byte + 8 chars (truncate/pad). ===*/
static void test_pstring_fixed(void) {
    const char *src =
        "type rVer {\n"
        "  pstring[8];\n"
        "};\n"
        "resource rVer(1) {\n"
        "  \"v1.0\"\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = { 0x04, 'v','1','.','0', 0,0,0,0 };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== named-enum field: body uses a name -> emits its value. ===*/
static void test_named_enum(void) {
    const char *src =
        "type rJust {\n"
        "  integer leftJust, centerJust, fullJust, rightJust = -1;\n"
        "};\n"
        "resource rJust(1) {\n"
        "  rightJust\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    /* rightJust explicitly = -1 -> 0xFFFF as a word. */
    const uint8_t exp[] = { 0xFF, 0xFF };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== REGRESSION GUARD: rCustomScheme is UNTEMPLATED -> raw-hex passthrough
      MUST be byte-identical to the pre-encoder behavior. ===*/
static void test_custom_scheme_raw_unchanged(void) {
    const char *src =
        "resource rCustomScheme(128) {\n"
        "  $\"DEADBEEF 01020304 A5A5A5A5\"\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = {
        0xDE,0xAD,0xBE,0xEF, 0x01,0x02,0x03,0x04, 0xA5,0xA5,0xA5,0xA5
    };
    ASSERT(rf->resources[0].type == rCustomScheme);
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== Ledger REZ-01.  This asserted the SILENT FALLBACK, which is the defect: an UNSUPPORTED templated type (contains a `string`
      field the MVP encoder can't emit) must now FAIL THE COMPILE, naming the construct. ===*/
static void test_unsupported_is_refused(void) {
    const char *src =
        "type rMsg {\n"
        "  wstring[4];\n"        /* REZ-17: plain wstring is measured and encoded;
                                    the fixed-length form is not measured */
        "};\n"
        "resource rMsg(1) {\n"
        "  \"hi\"\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(!parse_src(rf, src));
    /* And it must say WHICH construct, not merely "failed". */
    /* Ledger REZ-01: `string` and `cstring` are IMPLEMENTED now, so this
     * case moved to `wstring`, whose word-length framing is still not
     * something to guess at.  The refusal must still name the construct;
     * `test_rez_fixes` asserts the emitted bytes of the two that were
     * implemented, so this test cannot silently become vacuous. */
    ASSERT(strstr(rez_get_error(rf), "wstring") != NULL);
    rez_file_free(rf);
    PASS();
}

/*=== rWindParam1: the documented fixed-layout window-param resource.
      Layout (from TypesIIGS.r:519-538), all LE:
        integer=$50 (2), integer (2), longint (4), longint (4), rect (8),
        longint (4), point(4) x5 (20), longint (4), integer (2),
        fill long[3] (12), rect (8), longint (4)  [behind/infront enum],
        longint (4), integer (2)
      = 2+2+4+4+8+4+20+4+2+12+8+4+4+2 = 80 bytes (== $50, the length word). ===*/
static void test_rWindParam1_fixed_layout(void) {
    const char *src =
        "type rWindParam1 {\n"
        "  integer = $50;\n"
        "  integer;\n"
        "  longint;\n"
        "  longint;\n"
        "  rect;\n"
        "  longint;\n"
        "  point;\n point;\n point;\n point;\n point;\n"
        "  longint;\n"
        "  integer;\n"
        "  fill long[3];\n"
        "  rect;\n"
        "  longint behind=0, infront=-1;\n"
        "  longint;\n"
        "  integer;\n"
        "};\n"
        "resource rWindParam1(1) {\n"
        /* REZ-14a: the length is the constant `integer = $50`, not in the body. */
        "  0x000C,\n"                    /* frame bits */
        "  0x00000000,\n"               /* title ref */
        "  0x11223344,\n"               /* refcon */
        "  {0,0,100,200},\n"            /* zoom rect */
        "  0x00000000,\n"               /* color ID */
        "  {0,0},{100,200},{400,640},{16,16},{16,16},\n" /* 5 points */
        "  0x00000000,\n"               /* info refcon */
        "  0x0000,\n"                   /* info height */
        "  {0,0,20,200},\n"            /* position rect */
        "  infront,\n"                  /* wPlane enum = -1 */
        "  0x00000000,\n"               /* storage */
        "  0x0000\n"                    /* in verb */
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = {
        0x50,0x00,                                  /* length $50 */
        0x0C,0x00,                                  /* frame bits */
        0x00,0x00,0x00,0x00,                        /* title ref */
        0x44,0x33,0x22,0x11,                        /* refcon */
        0x00,0x00, 0x00,0x00, 0x64,0x00, 0xC8,0x00, /* zoom rect 0,0,100,200 */
        0x00,0x00,0x00,0x00,                        /* color ID */
        0x00,0x00, 0x00,0x00,                       /* pt 0,0 */
        0x64,0x00, 0xC8,0x00,                       /* pt 100,200 */
        0x90,0x01, 0x80,0x02,                       /* pt 400,640 */
        0x10,0x00, 0x10,0x00,                       /* pt 16,16 */
        0x10,0x00, 0x10,0x00,                       /* pt 16,16 */
        0x00,0x00,0x00,0x00,                        /* info refcon */
        0x00,0x00,                                  /* info height */
        0,0,0,0, 0,0,0,0, 0,0,0,0,                  /* fill long[3] */
        0x00,0x00, 0x00,0x00, 0x14,0x00, 0xC8,0x00, /* position 0,0,20,200 */
        0xFF,0xFF,0xFF,0xFF,                        /* wPlane infront=-1 */
        0x00,0x00,0x00,0x00,                        /* storage */
        0x00,0x00                                   /* in verb */
    };
    ASSERT(sizeof(exp) == 80);
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== PHASE 3 KEYSTONE — rMenuBar ($8008, TypesIIGS.r:654-665).
      Layout:
        integer = 0          (version, body omits -> default 0x0000)
        integer = 0x8000     (ref-base flag, body omits -> default 0x8000)
        array { longint; }   (menu template ID list — body supplies the group)
        longint = 0          (RezIIGS==1 null-longint list terminator)
      The body is a single brace group of menu IDs; the two leading words and
      the trailing terminator are emitted from the template defaults.  This is
      the array engine: array group emission + leading-default + null
      terminator. ===*/
static void test_rMenuBar_array_byte_exact(void) {
    const char *src =
        "type rMenuBar {\n"
        "  integer = 0;\n"
        "  integer = 0x8000;\n"
        "  array {\n"
        "    longint;\n"
        "  };\n"
        "  longint = 0;\n"   /* RezIIGS==1 terminator */
        "};\n"
        "resource rMenuBar(1) {\n"
        "  {\n"
        "    0x00000101,\n"   /* AppleMenuID */
        "    0x00000102,\n"   /* FileMenuID */
        "    0x00000103\n"    /* EditMenuID */
        "  }\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = {
        0x00,0x00,                  /* version 0 */
        0x00,0x80,                  /* 0x8000 ref-base */
        0x01,0x01,0x00,0x00,        /* menu ID 0x0101 LE */
        0x02,0x01,0x00,0x00,        /* menu ID 0x0102 LE */
        0x03,0x01,0x00,0x00,        /* menu ID 0x0103 LE */
        0x00,0x00,0x00,0x00         /* null-longint terminator */
    };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== rStringList ($8007, TypesIIGS.r:443-448): the $$Countof path.
        integer = $$Countof(StringArray);   (count word, emitted = elem count)
        array StringArray { pstring; };
      Count is emitted BEFORE the array it sizes -> exercises the pre-reserve +
      backpatch.  No terminator. ===*/
static void test_rStringList_countof(void) {
    const char *src =
        "type rStringList {\n"
        "  integer = $$Countof(StringArray);\n"
        "  array StringArray {\n"
        "    pstring;\n"
        "  };\n"
        "};\n"
        "resource rStringList(1) {\n"
        "  {\n"
        "    \"a\",\n"
        "    \"bb\",\n"
        "    \"ccc\"\n"
        "  }\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = {
        0x03,0x00,                  /* $$Countof = 3 */
        0x01,'a',                   /* pstring "a" */
        0x02,'b','b',               /* pstring "bb" */
        0x03,'c','c','c'            /* pstring "ccc" */
    };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== rToolStartup-shaped: count + MULTI-field array element where the body
      supplies values for EVERY leading field (no defaulted-skip).  This is the
      clean multi-field array case the Phase-3 engine handles byte-exact; the
      defaulted-field POSITIONAL SKIP that real rToolStartup bodies use
      ("$C080, {records}" omitting the leading flags word) is the Phase-4
      defaulted-skip resolution and is NOT covered here (see report). ===*/
static void test_multifield_array_explicit(void) {
    const char *src =
        "type rToolRecs {\n"
        "  integer;\n"                          /* flags  (body supplies) */
        "  integer;\n"                          /* mode   (body supplies) */
        "  integer = $$Countof(TOOLRECS);\n"    /* count */
        "  array TOOLRECS {\n"
        "    integer;\n"                        /* ToolNumber */
        "    integer;\n"                        /* version */
        "  };\n"
        "};\n"
        "resource rToolRecs(1) {\n"
        "  0x0000,\n"            /* flags */
        "  0x0080,\n"            /* mode */
        "  {\n"
        "    3, 0,\n"
        "    4, 0,\n"
        "    5, 0\n"
        "  }\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = {
        0x00,0x00,                  /* flags */
        0x80,0x00,                  /* mode 0x0080 */
        0x03,0x00,                  /* $$Countof(TOOLRECS) = 3 */
        0x03,0x00, 0x00,0x00,       /* tool 3, ver 0 */
        0x04,0x00, 0x00,0x00,       /* tool 4, ver 0 */
        0x05,0x00, 0x00,0x00        /* tool 5, ver 0 */
    };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== PHASE 4 KEYSTONE — switch/case on a rControlTemplate-style type.
      The control template (rControlTemplate $8004) is a discriminated union:
        integer    pCount        (common)
        longint    id            (common)
        rect       bounds        (common)
        switch {
          case SimpleButtonControl: key longint = 0x80000000;
            integer flags; integer moreFlags;
            longint refcon; longint titleRef; longint colorTableRef;
          case CheckControl:        key longint = 0x82000000;
            integer flags; integer moreFlags;
            longint refcon; longint titleRef;
            integer value;                            <- variant-only field
            longint colorTableRef;
        };
      The body selects ONE case by name; the encoder emits the common fields,
      then the case's KEY constant, then the variant fields.  Two variants are
      proven byte-exact (different key + different field set/length). ===*/
static void test_rControlTemplate_switch_button(void) {
    const char *src =
        "type rControlTemplate {\n"
        "  integer;\n"               /* pCount */
        "  longint;\n"               /* id */
        "  rect;\n"                   /* bounds */
        "  switch {\n"
        "    case SimpleButtonControl:\n"
        "      key longint = 0x80000000;\n"
        "      integer;\n"            /* flags */
        "      integer;\n"            /* moreFlags */
        "      longint;\n"            /* refcon */
        "      longint;\n"            /* titleRef */
        "      longint;\n"            /* colorTableRef */
        "    case CheckControl:\n"
        "      key longint = 0x82000000;\n"
        "      integer;\n"            /* flags */
        "      integer;\n"            /* moreFlags */
        "      longint;\n"            /* refcon */
        "      longint;\n"            /* titleRef */
        "      integer;\n"            /* value */
        "      longint;\n"            /* colorTableRef */
        "  };\n"
        "};\n"
        "resource rControlTemplate(1) {\n"
        "  6, 0x00000101, {10,10,30,110},\n"
        "  SimpleButtonControl {\n"
        "    0x0000, 0x0002, 0x11223344, 0x55667788, 0x00000000\n"
        "  }\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = {
        0x06,0x00,                              /* pCount 6 */
        0x01,0x01,0x00,0x00,                    /* id 0x0101 LE */
        0x0A,0x00, 0x0A,0x00, 0x1E,0x00, 0x6E,0x00, /* rect 10,10,30,110 */
        0x00,0x00,0x00,0x80,                    /* KEY 0x80000000 LE */
        0x00,0x00,                              /* flags */
        0x02,0x00,                              /* moreFlags */
        0x44,0x33,0x22,0x11,                    /* refcon */
        0x88,0x77,0x66,0x55,                    /* titleRef */
        0x00,0x00,0x00,0x00                     /* colorTableRef */
    };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

static void test_rControlTemplate_switch_check(void) {
    const char *src =
        "type rControlTemplate {\n"
        "  integer;\n"
        "  longint;\n"
        "  rect;\n"
        "  switch {\n"
        "    case SimpleButtonControl:\n"
        "      key longint = 0x80000000;\n"
        "      integer; integer; longint; longint; longint;\n"
        "    case CheckControl:\n"
        "      key longint = 0x82000000;\n"
        "      integer; integer; longint; longint; integer; longint;\n"
        "  };\n"
        "};\n"
        "resource rControlTemplate(1) {\n"
        "  7, 0x00000202, {0,0,16,16},\n"
        "  CheckControl {\n"
        "    0x0000, 0x0000, 0xAABBCCDD, 0x00000009, 0x0001, 0x00000000\n"
        "  }\n"
        "};\n";
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = {
        0x07,0x00,                              /* pCount 7 */
        0x02,0x02,0x00,0x00,                    /* id 0x0202 LE */
        0x00,0x00, 0x00,0x00, 0x10,0x00, 0x10,0x00, /* rect 0,0,16,16 */
        0x00,0x00,0x00,0x82,                    /* KEY 0x82000000 LE (CheckControl) */
        0x00,0x00,                              /* flags */
        0x00,0x00,                              /* moreFlags */
        0xDD,0xCC,0xBB,0xAA,                    /* refcon */
        0x09,0x00,0x00,0x00,                    /* titleRef */
        0x01,0x00,                              /* value (variant-only) */
        0x00,0x00,0x00,0x00                     /* colorTableRef */
    };
    ASSERT(data_eq(rf, exp, sizeof exp));
    rez_file_free(rf);
    PASS();
}

/*=== Ledger REZ-01, then REZ-09/REZ-11.  A switch case this compiler cannot
      encode must FAIL THE COMPILE, naming the construct, never take the silent
      raw fallback.  REZ-09 made `optional Fields { }` encodable (the old
      fixture now compiles, checked byte for byte below); REZ-11 keeps an
      unencodable case and refuses it, by name, when a body selects it. ===*/
static void test_switch_complex_is_refused(void) {
    const char *type =
        "type rCtlComplex {\n"
        "  integer;\n"
        "  switch {\n"
        "    case ButtonX:\n"
        "      key longint = 0x80000000;\n"
        "      optional Fields { integer; integer; };\n"
        "    case BitsX:\n"
        "      key longint = 0x80000001;\n"
        "BitsLab: integer;\n"
        "      integer = $$BitField(BitsLab, 0, 13);\n"
        "  };\n"
        "};\n";
    char src[1024];
    snprintf(src, sizeof(src), "%sresource rCtlComplex(1) { 0x1234, ButtonX {{5,6}} };\n", type);
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    const uint8_t exp[] = { 0x34,0x12, 0x00,0x00,0x00,0x80, 0x05,0x00, 0x06,0x00 };
    ASSERT(data_eq(rf, exp, sizeof(exp)));
    rez_file_free(rf);

    snprintf(src, sizeof(src), "%sresource rCtlComplex(2) { 0x1234, BitsX {7} };\n", type);
    rf = rez_file_create();
    ASSERT(!parse_src(rf, src));
    /* And it must say WHICH construct, not merely "failed". */
    ASSERT(strstr(rez_get_error(rf), "BitField") != NULL);
    rez_file_free(rf);
    PASS();
}

/* Explicit empty strings stay empty (and must not reuse the previous
 * field's decoded length, REZ-01), while missing/omitted string fields
 * must be diagnosed as errors (Opus 5.6 audit v3.0.2). */
static void test_omitted_strings_are_empty(void) {
    const char *explicit_empty[] = {
        "type rOmitted { pstring; pstring; }; resource rOmitted(1) { \"abc\", \"\" };",
        "type rOmitted { pstring; cstring; }; resource rOmitted(1) { \"abc\", \"\" };",
        "type rOmitted { pstring; string[4]; }; resource rOmitted(1) { \"abc\", \"\" };"
    };
    const char *missing[] = {
        "type rOmitted { pstring; pstring; }; resource rOmitted(1) { \"abc\" };",
        "type rOmitted { pstring; cstring; }; resource rOmitted(1) { \"abc\" };",
        "type rOmitted { pstring; string[4]; }; resource rOmitted(1) { \"abc\" };"
    };
    const uint8_t expected[] = {3, 'a', 'b', 'c', 0, 0, 0, 0};
    for (size_t i = 0; i < sizeof(explicit_empty) / sizeof(explicit_empty[0]); ++i) {
        rez_file_t *rf = rez_file_create();
        ASSERT(parse_src(rf, explicit_empty[i]));
        ASSERT(data_eq(rf, expected, i == 2 ? 8 : 5));
        rez_file_free(rf);
    }
    for (size_t i = 0; i < sizeof(missing) / sizeof(missing[0]); ++i) {
        rez_file_t *rf = rez_file_create();
        ASSERT(!parse_src(rf, missing[i]));
        ASSERT(strstr(rez_get_error(rf), "missing value") != NULL);
        rez_file_free(rf);
    }
    PASS();
}

static void test_body_expressions_keep_field_boundaries(void) {
    const char *src =
        "#define kBase 5\n"
        "type rExpr { integer; integer; integer; integer; integer; };\n"
        "resource rExpr(1) { 1 + 2 * 3, (kBase << 4) | 3, -2, ~0 & $ff, +9 };\n";
    const uint8_t expected[] = {7, 0, 83, 0, 254, 255, 255, 0, 9, 0};
    rez_file_t *rf = rez_file_create();
    ASSERT(parse_src(rf, src));
    ASSERT(data_eq(rf, expected, sizeof(expected)));
    rez_file_free(rf);
    PASS();
}

static void test_extra_body_values_are_refused(void) {
    const char *src = "type rBad { integer; }; resource rBad(1) { 1, 2 };";
    rez_file_t *rf = rez_file_create();
    ASSERT(!parse_src(rf, src));
    ASSERT(rf->count == 0);
    ASSERT(strstr(rez_get_error(rf), "rBad") != NULL);
    rez_file_free(rf);
    PASS();
}

static void test_geometry_requires_every_coordinate(void) {
    const char *sources[] = {
        "type rBad { rect; }; resource rBad(1) { BAD };",
        "type rBad { point; }; resource rBad(1) { 1 };",
        "type rBad { rect; integer; }; resource rBad(1) { {1,2}, 99 };",
        "type rBad { point; }; resource rBad(1) { {1,2,3} };",
        "type rBad { rect; }; resource rBad(1) { {1,2,\"bad\",4} };"
    };
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); ++i) {
        rez_file_t *rf = rez_file_create();
        ASSERT(!parse_src(rf, sources[i]));
        ASSERT(rf->count == 0);
        ASSERT(strstr(rez_get_error(rf), "rBad") != NULL);
        rez_file_free(rf);
    }
    PASS();
}

int main(void) {
    printf("reziigs typed-template encoder tests\n");
    RUN_TEST(rMenuItem_byte_exact);
    RUN_TEST(default_field_emitted);
    RUN_TEST(point_rect);
    RUN_TEST(fill_zero_run);
    RUN_TEST(pstring_fixed);
    RUN_TEST(omitted_strings_are_empty);
    RUN_TEST(body_expressions_keep_field_boundaries);
    RUN_TEST(extra_body_values_are_refused);
    RUN_TEST(geometry_requires_every_coordinate);
    RUN_TEST(named_enum);
    RUN_TEST(custom_scheme_raw_unchanged);
    RUN_TEST(unsupported_is_refused);
    RUN_TEST(rWindParam1_fixed_layout);
    RUN_TEST(rMenuBar_array_byte_exact);
    RUN_TEST(rStringList_countof);
    RUN_TEST(multifield_array_explicit);
    RUN_TEST(rControlTemplate_switch_button);
    RUN_TEST(rControlTemplate_switch_check);
    RUN_TEST(switch_complex_is_refused);
    printf("\nResults: %d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}
