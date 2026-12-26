/* stddef.h - Standard Definitions for cciigs */

#ifndef __STDDEF_H__
#define __STDDEF_H__

#ifndef __SIZE_T_DEFINED
#define __SIZE_T_DEFINED
typedef unsigned int size_t;
#endif

typedef int ptrdiff_t;

#ifndef NULL
#define NULL ((void *)0)
#endif

#endif /* __STDDEF_H__ */
