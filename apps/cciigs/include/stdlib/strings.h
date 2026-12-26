/* strings.h - APW C / MPW IIgs C string conversions for cciigs.
 *
 * Ledger C-iface (owner decision 9, ORCA/MPW compatible).  GS/OS's LogonCDEV
 * includes <strings.h> for c2pstr and p2cstr, which convert a string in place
 * between C form (NUL-terminated) and Pascal form (length byte first) and
 * return it.  The C library's <string.h> functions come with it, as LogonCDEV
 * also calls strcpy and strlen.
 */
#ifndef _STRINGS_H
#define _STRINGS_H

#include <string.h>

char *c2pstr(char *s);
char *p2cstr(char *s);

#endif
