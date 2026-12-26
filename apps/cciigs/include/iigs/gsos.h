/* gsos.h - GS/OS file system calls for cciigs */
#ifndef _IIGS_GSOS_H
#define _IIGS_GSOS_H

#include <iigs/types.h>

/* GS/OS call numbers */
#define GSCreate        0x2001
#define GSDestroy       0x2002
#define GSChangePath    0x2004
#define GSSetFileInfo   0x2005
#define GSGetFileInfo   0x2006
#define GSVolume        0x2008
#define GSSetPrefix     0x2009
#define GSGetPrefix     0x200A
#define GSOpen          0x2010
#define GSNewLine       0x2011
#define GSRead          0x2012
#define GSWrite         0x2013
#define GSClose         0x2014
#define GSFlush         0x2015
#define GSSetMark       0x2016
#define GSGetMark       0x2017
#define GSSetEOF        0x2018
#define GSGetEOF        0x2019
#define GSSetLevel      0x201A
#define GSGetLevel      0x201B
#define GSGetDirEntry   0x201C
#define GSGetDevNum     0x2020
#define GSGetLastDev    0x2021
#define GSReadBlock     0x2022
#define GSWriteBlock    0x2023
#define GSFormat        0x2024
#define GSEraseDisk     0x2025

/* File access modes */
#define readEnable      0x0001
#define writeEnable     0x0002
#define readWriteEnable 0x0003

/* File types */
#define fileTypeNone    0x00
#define fileTypeSRC     0x04
#define fileTypeEXE     0x06
#define fileTypeBIN     0xB3
#define fileTypeSYS     0xFF
#define fileTypeTXT     0x04
#define fileTypeS16     0xB3

/* GS/OS string types */
typedef struct {
    Word length;
    char text[256];         /* Variable length */
} GSString255;

typedef struct {
    Word length;
    char text[1];           /* Variable length */
} GSString;

typedef struct {
    Word bufSize;           /* Total buffer size */
    GSString text;          /* Returned string */
} ResultBuf255;

/* Parameter blocks */
typedef struct {
    Word pCount;            /* Parameter count */
    Word refNum;            /* Reference number */
    GSString255 *pathname;  /* Pathname */
    Word requestAccess;     /* Access mode */
    Word resourceNumber;    /* Resource fork number */
    Word access;            /* Returned access */
    Word fileType;
    LongWord auxType;
    Word storageType;
    LongWord createDateTime;
    LongWord modDateTime;
    LongWord optionList;
    LongWord eof;
    LongWord blocksUsed;
    LongWord resourceEOF;
    LongWord resourceBlocks;
} OpenRecGS;

typedef struct {
    Word pCount;
    Word refNum;
} CloseRecGS;

typedef struct {
    Word pCount;
    Word refNum;
    Pointer dataBuffer;
    LongWord requestCount;
    LongWord transferCount;
} IORecGS;

typedef struct {
    Word pCount;
    GSString255 *pathname;
    Word access;
    Word fileType;
    LongWord auxType;
    Word storageType;
    LongWord createDateTime;
    LongWord modDateTime;
    LongWord optionList;
    LongWord eof;
    LongWord blocksUsed;
    LongWord resourceEOF;
    LongWord resourceBlocks;
} FileInfoRecGS;

typedef struct {
    Word pCount;
    GSString255 *pathname;
    Word access;
    Word fileType;
    LongWord auxType;
    Word storageType;
    LongWord eof;
    LongWord resourceEOF;
} CreateRecGS;

typedef struct {
    Word pCount;
    Word refNum;
    LongWord position;
} PositionRecGS;

typedef struct {
    Word pCount;
    Word refNum;
    LongWord eof;
} EOFRecGS;

/* GS/OS inline call (via toolbox dispatch JSL $E100A8) */
Word GSOSCall(Word callNum, Pointer pBlock);

/* Class-1 GS/OS calls (Phase 4 C-GSOSCALL prototype path).
 *
 * Each takes a single Pointer to its (already-built) class-1 parameter block
 * and returns the GS/OS error Word (0 == no error).  cciigs recognizes these
 * names via the C-SIGDB (sigdb_find_gsos) and lowers a call DIRECTLY to the
 * inline class-1 dispatch — jsl $E100A8 ; dc i2'selector' ; dc i4'<block ptr>'
 * — the same byte shape the asm _GSOSCALL desugar produces.  Declaring them as
 * functions is what makes the call site a TYPE_FUNCTION the lowering keys on. */
Word CreateGS(Pointer pBlock);
Word DestroyGS(Pointer pBlock);
Word ChangePathGS(Pointer pBlock);
Word SetFileInfoGS(Pointer pBlock);
Word GetFileInfoGS(Pointer pBlock);
Word VolumeGS(Pointer pBlock);
Word SetPrefixGS(Pointer pBlock);
Word GetPrefixGS(Pointer pBlock);
Word OpenGS(Pointer pBlock);
Word ReadGS(Pointer pBlock);
Word WriteGS(Pointer pBlock);
Word CloseGS(Pointer pBlock);
Word FlushGS(Pointer pBlock);
Word SetMarkGS(Pointer pBlock);
Word GetMarkGS(Pointer pBlock);
Word SetEOFGS(Pointer pBlock);
Word GetEOFGS(Pointer pBlock);
Word GetDirEntryGS(Pointer pBlock);

#endif /* _IIGS_GSOS_H */
