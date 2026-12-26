/* ucsd_compat.h — UCSD-Pascal compat shim, C edition.
 *
 * Mirrors validation/wizardry_port/ucsd_compat.p (Pascal) so that the
 * C port of Wizardry source can stay textually close to the Pascal
 * port while reading the same intrinsic names.
 *
 * Three layers:
 *   - Bridge functions (putchar, print_int, print_ln) defined in
 *     c_bridge.s — call into rt.s entry points.
 *   - Compat shims (gotoxy, unitread, etc.) defined in ucsd_compat.c.
 *   - This header declares both.
 *
 * Note: cciigs has no printf, so callers use putchar / print_str /
 * print_int / print_ln explicitly, mirroring the WRITE / WRITELN
 * decomposition that pciigs already does internally.
 */

#ifndef UCSD_COMPAT_H
#define UCSD_COMPAT_H

/* Bridge primitives (c_bridge.s) */
void putchar(int c);
void print_int(int n);
void print_ln(void);

/* String output helper */
void print_str(char *s);

/* UCSD intrinsic shims */
void gotoxy(int x, int y);
int  keypress(void);
void unitread(int unit_no, int buf_addr, int count, int block, int mode);
void unitwrite(int unit_no, int buf_addr, int count, int block, int mode);
int  ucsd_ioresult(void);
void release(int mark);
int  mark(void);

#endif
