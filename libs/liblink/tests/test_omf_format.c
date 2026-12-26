/* test_omf_format.c — pins omf_format.h so the single-sourced OMF v2.1 layout
 * cannot silently drift. The build-time _Static_asserts catch a typo'd constant
 * before any binary is produced; the runtime main() gives ctest a pass/fail and
 * documents the cross-field relationships a reviewer would otherwise verify by
 * hand. Offsets + sizes ONLY — no codec behavior is exercised here. */
#include "omf_format.h"
#include <stdio.h>

/* --- exact canonical values (the spec) ----------------------------------- */
_Static_assert(OMF_OFF_BYTECNT    == 0x00, "BYTECNT offset");
_Static_assert(OMF_OFF_RESSPC     == 0x04, "RESSPC offset");
_Static_assert(OMF_OFF_LENGTH     == 0x08, "LENGTH offset");
_Static_assert(OMF_OFF_LABLEN     == 0x0D, "LABLEN offset");
_Static_assert(OMF_OFF_NUMLEN     == 0x0E, "NUMLEN offset");
_Static_assert(OMF_OFF_VERSION    == 0x0F, "VERSION offset");
_Static_assert(OMF_OFF_BANKSIZE   == 0x10, "BANKSIZE offset");
_Static_assert(OMF_OFF_KIND       == 0x14, "KIND offset");
_Static_assert(OMF_OFF_ORG        == 0x18, "ORG offset");
_Static_assert(OMF_OFF_ALIGN      == 0x1C, "ALIGN offset");
_Static_assert(OMF_OFF_NUMSEX     == 0x20, "NUMSEX offset");
_Static_assert(OMF_OFF_LCBANK     == 0x21, "LCBANK offset");
_Static_assert(OMF_OFF_SEGNUM     == 0x22, "SEGNUM offset");
_Static_assert(OMF_OFF_ENTRY      == 0x24, "ENTRY offset");
_Static_assert(OMF_OFF_DISPNAME   == 0x28, "DISPNAME offset");
_Static_assert(OMF_OFF_DISPDATA   == 0x2A, "DISPDATA offset");
_Static_assert(OMF_FIXED_HEADER_SIZE == 44, "fixed header size");
_Static_assert(OMF_LOADNAME_LEN      == 10, "LOADNAME length");
_Static_assert(OMF_CRELOC_SIZE       == 7,  "cRELOC size");
_Static_assert(OMF_CINTERSEG_SIZE    == 8,  "cINTERSEG size");
_Static_assert(OMF_RELOC_FULL_SIZE   == 11, "full RELOC size");
_Static_assert(OMF_INTERSEG_FULL_SIZE== 15, "full INTERSEG size");

/* --- cross-field consistency (catches a single fat-fingered constant) ----- */
/* The header is a packed sequence of fixed-width fields; each field's offset
 * must equal the previous offset + the previous field's width. */
_Static_assert(OMF_OFF_RESSPC   == OMF_OFF_BYTECNT + 4,  "BYTECNT is u32");
_Static_assert(OMF_OFF_LENGTH   == OMF_OFF_RESSPC  + 4,  "RESSPC is u32");
_Static_assert(OMF_OFF_BANKSIZE == OMF_OFF_VERSION + 1,  "VERSION..BANKSIZE");
_Static_assert(OMF_OFF_KIND     == OMF_OFF_BANKSIZE+ 4,  "BANKSIZE is u32");
_Static_assert(OMF_OFF_ORG      == OMF_OFF_KIND    + 4,  "KIND + reserved(2)+2");
_Static_assert(OMF_OFF_ALIGN    == OMF_OFF_ORG     + 4,  "ORG is u32");
_Static_assert(OMF_OFF_SEGNUM   == OMF_OFF_NUMSEX  + 2,  "NUMSEX..SEGNUM");
_Static_assert(OMF_OFF_ENTRY    == OMF_OFF_SEGNUM  + 2,  "SEGNUM is u16");
_Static_assert(OMF_OFF_DISPNAME == OMF_OFF_ENTRY   + 4,  "ENTRY is u32");
_Static_assert(OMF_OFF_DISPDATA == OMF_OFF_DISPNAME+ 2,  "DISPNAME is u16");
/* DISPDATA (u16) is the last header field; the body's LOADNAME begins exactly at
 * the fixed-header boundary. */
_Static_assert(OMF_FIXED_HEADER_SIZE == OMF_OFF_DISPDATA + 2, "header ends after DISPDATA");
_Static_assert(OMF_MIN_SEGMENT_SIZE  == OMF_FIXED_HEADER_SIZE + OMF_LOADNAME_LEN + 1,
               "min size = header + LOADNAME + SEGNAME-len");
/* Record sizes = opcode(1) + the field widths the codec writes. */
_Static_assert(OMF_CRELOC_SIZE        == 1 + 1 + 1 + 2 + 2,         "cRELOC field breakdown");
_Static_assert(OMF_CINTERSEG_SIZE     == 1 + 1 + 1 + 2 + 1 + 2,     "cINTERSEG field breakdown");
_Static_assert(OMF_RELOC_FULL_SIZE    == 1 + 1 + 1 + 4 + 4,         "full RELOC field breakdown");
_Static_assert(OMF_INTERSEG_FULL_SIZE == 1 + 1 + 1 + 4 + 2 + 2 + 4, "full INTERSEG field breakdown");

int main(void) {
    /* The _Static_asserts above already failed the build on any drift; reaching
     * main means the pins hold. Keep a runtime line so ctest reports a verdict. */
    printf("test_omf_format: OMF v2.1 layout pinned (header=%d, DISPDATA=0x%02X, "
           "cRELOC=%d, cINTERSEG=%d)\n",
           OMF_FIXED_HEADER_SIZE, OMF_OFF_DISPDATA, OMF_CRELOC_SIZE, OMF_CINTERSEG_SIZE);
    return 0;
}
