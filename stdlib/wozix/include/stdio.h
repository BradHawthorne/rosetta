/*
 * stdio.h — Standard I/O
 *
 * Buffered file I/O with printf/scanf family.
 * Maps to syscalls (open/read/write/close) via BRK.
 */

#ifndef _STDIO_H
#define _STDIO_H

#include "wozix.h"

#define EOF         (-1)
#define BUFSIZ      512
#define FOPEN_MAX   16
#define FILENAME_MAX 57     /* filesystem max filename */

/* Buffering modes */
#define _IOFBF  0           /* fully buffered */
#define _IOLBF  1           /* line buffered */
#define _IONBF  2           /* unbuffered */

typedef struct {
    int     fd;             /* underlying file descriptor */
    int     flags;          /* read/write/error/eof flags */
    char   *buf;            /* I/O buffer */
    int     buf_size;       /* buffer capacity */
    int     buf_pos;        /* current position in buffer */
    int     buf_len;        /* valid bytes in buffer (read mode) */
    int     buf_mode;       /* _IOFBF, _IOLBF, _IONBF */
} FILE;

/* Standard streams (initialized by crt0/prt0) */
extern FILE *stdin;
extern FILE *stdout;
extern FILE *stderr;

/* File operations */
FILE *fopen(const char *path, const char *mode);
int   fclose(FILE *f);
int   fflush(FILE *f);

/* Formatted I/O */
int   printf(const char *fmt, ...);
int   fprintf(FILE *f, const char *fmt, ...);
int   sprintf(char *buf, const char *fmt, ...);
int   snprintf(char *buf, size_t size, const char *fmt, ...);

/* Character I/O */
int   fgetc(FILE *f);
int   fputc(int c, FILE *f);
int   getchar(void);
int   putchar(int c);
char *fgets(char *buf, int size, FILE *f);
int   fputs(const char *s, FILE *f);
int   puts(const char *s);

/* Block I/O */
size_t fread(void *buf, size_t size, size_t count, FILE *f);
size_t fwrite(const void *buf, size_t size, size_t count, FILE *f);

/* Positioning */
int   fseek(FILE *f, long offset, int whence);
long  ftell(FILE *f);
void  rewind(FILE *f);

/* Status */
int   feof(FILE *f);
int   ferror(FILE *f);
void  clearerr(FILE *f);

/* Error */
void  perror(const char *msg);

#define SEEK_SET    0
#define SEEK_CUR    1
#define SEEK_END    2

#endif /* _STDIO_H */
