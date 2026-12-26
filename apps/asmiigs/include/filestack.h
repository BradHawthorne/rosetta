#ifndef ASMIIGS_FILESTACK_H
#define ASMIIGS_FILESTACK_H

#include <stdbool.h>

#include <stdio.h>

typedef struct filestack_s file_stack_t;

file_stack_t* filestack_create(void);
void filestack_free(file_stack_t *fs);
void filestack_add_include_path(file_stack_t *fs, const char *path);
void filestack_set_include_paths(file_stack_t *fs, const char **paths, int count);
int filestack_push(file_stack_t *fs, const char *filename);
/* Argument policy belongs to each include frame, not to its caller. */
int filestack_configure_macro_args(file_stack_t *fs, const char *const *specs,
                                  int count, int default_policy);
int filestack_macro_args(file_stack_t *fs);
bool filestack_set_macro_args(file_stack_t *fs, int policy); /* -2 = DEFAULT */
const char* filestack_readline(file_stack_t *fs);
/* Ledger ASM-01.  filestack_readline() fills a fixed 1024-byte buffer.  On
 * overflow it used to fall out of its loop, return the truncated 1023
 * characters, and hand back the REMAINDER OF THE PHYSICAL LINE as the next
 * logical line -- silently, with no line-number correction, so a later error
 * also pointed at the wrong line.  A long comment could therefore have its tail
 * assembled as code.
 *
 * The reader has no error channel of its own, so it records the overflow here
 * and the caller turns it into a located, fatal diagnostic.  Returns true once
 * per overflowing line; `*out_line` receives the line number it began on. */
bool filestack_take_overflow(file_stack_t *fs, int *out_line);

const char* filestack_current_file(file_stack_t *fs);
int filestack_depth(file_stack_t *fs);       /* open files */
void filestack_end_top(file_stack_t *fs);    /* ASM-149: finish the top file now */
/* Ledger ASM-191.  ORCA/M 2.0 Assembler Reference pp. 343 and 347-348 and the
 * APW Assembler Reference pp. 6-20/6-21: an open-code AGO or AIF searches the
 * source file that holds it for its sequence symbol (`.name` in column 1):
 * forward to the end of the file, then backward from the line before the
 * branch, and never into a COPY or APPEND file.  The reader streams its file,
 * so the search scans the top file's physical lines directly and leaves the
 * read position unchanged; a backward branch then repositions the stream with
 * filestack_seek_top(). */
typedef struct { long offset; int line_number; } filestack_mark_t;
/* `name` is without its `.` or `^` and compares case-insensitively.  forward:
 * the first match after the current read position.  Otherwise the last match
 * on a line numbered below `before_line`. */
bool filestack_find_seq_symbol(file_stack_t *fs, const char *name, bool forward,
                               int before_line, filestack_mark_t *out);
bool filestack_seek_top(file_stack_t *fs, const filestack_mark_t *mark);
int filestack_current_line(file_stack_t *fs);
void filestack_print_trace(file_stack_t *fs, FILE *out);

/* Dependency tracking for -MD flag */
int filestack_dep_count(file_stack_t *fs);
const char* filestack_dep_file(file_stack_t *fs, int index);

#endif /* ASMIIGS_FILESTACK_H */
