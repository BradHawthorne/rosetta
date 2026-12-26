/* string.h - String and Memory Operations for cciigs
 *
 * Provides C standard string/memory functions for Apple IIgs targets.
 * All functions are implemented as runtime stubs in rt.s.
 */

#ifndef __STRING_H__
#define __STRING_H__

#ifndef __SIZE_T_DEFINED
#define __SIZE_T_DEFINED
typedef unsigned int size_t;
#endif

#ifndef NULL
#define NULL ((void *)0)
#endif

size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
char *strcpy(char *dst, const char *src);
void *memcpy(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);

#endif /* __STRING_H__ */
