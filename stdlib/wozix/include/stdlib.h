/*
 * stdlib.h — General utilities
 */

#ifndef _STDLIB_H
#define _STDLIB_H

#include "wozix.h"

#define EXIT_SUCCESS    0
#define EXIT_FAILURE    1
#define NULL            ((void *)0)
#define RAND_MAX        32767

/* Memory */
void   *malloc(size_t size);
void    free(void *ptr);
void   *realloc(void *ptr, size_t size);
void   *calloc(size_t count, size_t size);

/* Process */
void    exit(int status);
void    abort(void);
int     atexit(void (*func)(void));
int     system(const char *command);

/* Conversion */
int     atoi(const char *str);
long    atol(const char *str);
long    strtol(const char *str, char **endptr, int base);
unsigned long strtoul(const char *str, char **endptr, int base);

/* Random */
int     rand(void);
void    srand(unsigned int seed);

/* Search and sort */
void    qsort(void *base, size_t nmemb, size_t size,
              int (*compar)(const void *, const void *));
void   *bsearch(const void *key, const void *base, size_t nmemb, size_t size,
               int (*compar)(const void *, const void *));

/* Environment */
char   *getenv(const char *name);
int     setenv(const char *name, const char *value, int overwrite);
int     unsetenv(const char *name);
int     putenv(char *string);

/* Absolute value */
int     abs(int n);
long    labs(long n);

#endif /* _STDLIB_H */
