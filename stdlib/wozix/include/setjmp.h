/*
 * setjmp.h — Non-local goto
 */

#ifndef _SETJMP_H
#define _SETJMP_H

typedef char jmp_buf[16];   /* 16-byte save area */

int  setjmp(jmp_buf env);
void longjmp(jmp_buf env, int val);

#endif /* _SETJMP_H */
