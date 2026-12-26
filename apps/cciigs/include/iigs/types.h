/* types.h - Apple IIgs base types for cciigs */
#ifndef _IIGS_TYPES_H
#define _IIGS_TYPES_H

/* ORCA/C-compatible IIgs types */
typedef unsigned char Byte;
typedef unsigned int Word;          /* 16-bit unsigned */
typedef unsigned long LongWord;     /* 32-bit unsigned */
typedef int Integer;                /* 16-bit signed */
typedef long LongInt;               /* 32-bit signed */
typedef unsigned char Boolean;
typedef char *Pointer;              /* 32-bit pointer */
typedef char **Handle;              /* 32-bit handle (pointer-to-pointer) */
typedef void (*VoidProcPtr)(void);
typedef int (*WordProcPtr)(void);

/* ABI-kind aliases used by the generated toolbox headers.
 *
 * Ledger CC-01: these lived in <iigs/tbox.h>, while <iigs/records.h> -- which
 * uses them for every field -- includes only <iigs/types.h>.  Including
 * records.h alone therefore hit an unknown type on the FIRST member of every
 * record, and the parser discarded it silently (see parser.c), so
 * `sizeof(ConsoleOutGSPB)` came out 0 against a documented 4.
 *
 * `tbByte` was never defined anywhere at all, though records.h uses it.
 *
 * They belong with the base types, not with the prototypes: records.h and
 * tbox.h both need them, and tbox.h already includes this header. */
typedef Byte     tbByte;
typedef Word     tbWord;
typedef LongWord tbLong;
typedef void    *tbPtr;

/* Toolbox error word */
typedef Word OSErr;

/* String types */
typedef char *StringPtr;            /* C string pointer */
typedef char **StringHandle;

/* Point and Rect (QuickDraw II) */
typedef struct {
    Integer v;                      /* Vertical coordinate */
    Integer h;                      /* Horizontal coordinate */
} Point;

typedef struct {
    Integer v1;                     /* Top-left vertical */
    Integer h1;                     /* Top-left horizontal */
    Integer v2;                     /* Bottom-right vertical */
    Integer h2;                     /* Bottom-right horizontal */
} Rect;

/* Color types */
typedef Word ColorValue;
typedef struct {
    Word size;                      /* Size of this table */
    ColorValue *colors;             /* Array of color values */
} ColorTable;

/* Fixed-point type */
typedef LongWord Fixed;            /* 16.16 fixed point */

/* TRUE/FALSE */
#ifndef TRUE
#define TRUE  1
#endif
#ifndef FALSE
#define FALSE 0
#endif

/* NULL */
#ifndef NULL
#define NULL ((void *)0)
#endif

#endif /* _IIGS_TYPES_H */
