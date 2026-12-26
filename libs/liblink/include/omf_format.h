#ifndef LIBLINK_OMF_FORMAT_H
#define LIBLINK_OMF_FORMAT_H
/*===========================================================================
 * omf_format.h — canonical OMF v2.1 segment-header byte offsets + record sizes.
 *
 * ONE source of truth for the on-disk layout, shared by liblink's reader
 * (parse_segment) and writer so their offsets cannot silently drift apart —
 * the read/write desync that produced this session's $1104/$110A bug class.
 * Offsets and sizes ONLY: no struct, no logic, no policy. The body-record
 * ENCODING POLICY (LCONST vs DS, cRELOC-vs-full selection) lives in the codec,
 * not here.
 *
 * NAMING: deliberately NOT named OMF_HEADER_SIZE — lib65816_omf.h already
 * defines OMF_HEADER_SIZE=48 as a conservative min-read guard. The REAL fixed
 * header is 44 bytes (0x2C); use OMF_FIXED_HEADER_SIZE.
 *
 *   field        off          field        off
 *   BYTECNT      0x00 (u32)   ORG          0x18 (u32)
 *   RESSPC       0x04 (u32)   ALIGN        0x1C (u32)
 *   LENGTH       0x08 (u32)   NUMSEX       0x20 (u8)
 *   reserved     0x0C (u8)    LCBANK       0x21 (u8)
 *   LABLEN       0x0D (u8)    SEGNUM       0x22 (u16)
 *   NUMLEN       0x0E (u8)    ENTRY        0x24 (u32)
 *   VERSION      0x0F (u8)    DISPNAME     0x28 (u16) -> LOADNAME
 *   BANKSIZE     0x10 (u32)   DISPDATA     0x2A (u16) -> body
 *   KIND         0x14 (u16)
 *   reserved     0x16 (u16)
 * Then LOADNAME(10)@0x2C, Pascal SEGNAME (LABLEN=0), body@DISPDATA.
 *=========================================================================*/

/* Header field byte offsets */
#define OMF_OFF_BYTECNT     0x00
#define OMF_OFF_RESSPC      0x04
#define OMF_OFF_LENGTH      0x08
#define OMF_OFF_RESERVED1   0x0C   /* oldKind */
#define OMF_OFF_LABLEN      0x0D
#define OMF_OFF_NUMLEN      0x0E
#define OMF_OFF_VERSION     0x0F
#define OMF_OFF_BANKSIZE    0x10
#define OMF_OFF_KIND        0x14
#define OMF_OFF_RESERVED2   0x16
#define OMF_OFF_ORG         0x18
#define OMF_OFF_ALIGN       0x1C
#define OMF_OFF_NUMSEX      0x20
#define OMF_OFF_LCBANK      0x21
#define OMF_OFF_SEGNUM      0x22
#define OMF_OFF_ENTRY       0x24
#define OMF_OFF_DISPNAME    0x28
#define OMF_OFF_DISPDATA    0x2A

/* Fixed sizes */
#define OMF_FIXED_HEADER_SIZE  44   /* 0x2C: through DISPDATA, before LOADNAME */
#define OMF_LOADNAME_LEN       10   /* fixed LOADNAME field at DISPNAME */
/* Minimum bytes to safely read a header + an empty SEGNAME: 44 + 10 + 1 len byte. */
#define OMF_MIN_SEGMENT_SIZE   (OMF_FIXED_HEADER_SIZE + OMF_LOADNAME_LEN + 1)

/* Body-record encoded sizes (opcode byte included) */
#define OMF_CRELOC_SIZE        7    /* $F5: op + size + shift + offset(2) + value(2) */
#define OMF_CINTERSEG_SIZE     8    /* $F6: op + size + shift + offset(2) + segnum(1) + segoff(2) */
#define OMF_RELOC_FULL_SIZE    11   /* $E2: op + size + shift + offset(4) + value(4) */
#define OMF_INTERSEG_FULL_SIZE 15   /* $E3: op + size + shift + offset(4) + file(2) + seg(2) + target(4) */

#endif /* LIBLINK_OMF_FORMAT_H */
