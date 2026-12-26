/* stdarg.h - Variable argument lists for Apple IIgs / cciigs */
/* Stack-based implementation for 65816 */
#ifndef _STDARG_H
#define _STDARG_H

typedef char *va_list;

/* Arguments are pushed right-to-left on the 65816 stack.
 * va_start sets ap to point just past the last fixed argument. */
/* Each argument occupies a word-aligned slot of its size, and a floating
 * one the ten bytes of the SANE extended it is pushed as (ledger CC-70):
 * the compiler knows the slot, so the step is its builtin's, not sizeof. */
#define va_start(ap, last) \
    ((ap) = (char *)&(last) + __builtin_va_slot(last))

#define va_arg(ap, type) __builtin_va_arg(ap, type)

#define va_end(ap) ((void)0)

#define va_copy(dest, src) ((dest) = (src))

#endif /* _STDARG_H */
