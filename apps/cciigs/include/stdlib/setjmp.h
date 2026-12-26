/* setjmp.h - Non-local jumps for Apple IIgs / cciigs */
#ifndef _SETJMP_H
#define _SETJMP_H

/*
 * jmp_buf saves 65816 CPU state:
 *   PC (3 bytes), SP (2), DP (2), DBR (1), P (1), A (2), X (2), Y (2)
 * Total: 15 bytes, padded to 16.
 */
typedef int jmp_buf[8];

int setjmp(jmp_buf env);
void longjmp(jmp_buf env, int val);

#endif /* _SETJMP_H */
