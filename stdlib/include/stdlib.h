/* stdlib.h - Standard Library for cciigs
 *
 * Provides memory allocation and program control for Apple IIgs targets.
 * Memory functions use the IIgs Memory Manager (Tool $02) via rt.s stubs.
 */

#ifndef __STDLIB_H__
#define __STDLIB_H__

typedef unsigned int size_t;

#define NULL ((void *)0)

void *malloc(size_t size);
void free(void *ptr);
void exit(int status);

int abs(int x);

#endif /* __STDLIB_H__ */
