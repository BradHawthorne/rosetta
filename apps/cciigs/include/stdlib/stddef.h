/* stddef.h - Standard definitions for Apple IIgs / cciigs */
#ifndef _STDDEF_H
#define _STDDEF_H

typedef unsigned long size_t;    /* 32-bit: covers 65816 24-bit address space */
typedef long ptrdiff_t;          /* 32-bit: pointer difference for 24-bit pointers */

#ifndef NULL
#define NULL ((void *)0)
#endif

#define offsetof(type, member) ((size_t)&(((type *)0)->member))

#endif /* _STDDEF_H */
