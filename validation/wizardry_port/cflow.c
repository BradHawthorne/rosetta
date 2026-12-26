/* cflow.c — regression guard for cciigs codegen bugs that only manifest at
 * runtime inside a non-main function (the pattern-based e2e suite, which
 * checks emitted assembly rather than execution, missed them all):
 *
 *   - for-loops leaked the step result each iteration, corrupting the
 *     function's saved return address on RTL                     (488e5d6)
 *   - a matched switch case left the controlling value on the stack,
 *     same corruption                                            (fdd3c4c)
 *   - `int *p = &x;` mis-typed the address as a word and orphaned its
 *     high byte, so the pointer was never initialized            (cedc54f)
 *   - a bare array name didn't decay to a pointer in rvalue context,
 *     so `f(arr)` passed the contents instead of the address     (f8fb817)
 *
 * Correct output: "15/22/60/5".
 */
#include "ucsd_compat.h"

int sumto(int n) {            /* for-loop in a function */
    int i, s;
    s = 0;
    for (i = 1; i <= n; i++) s = s + i;
    return s;
}

int classify(int n) {        /* switch (with return) in a function */
    switch (n) {
        case 1:  return 11;
        case 2:  return 22;
        default: return 99;
    }
}

int arrsum(int *a, int n) {  /* array decayed at the call site + for-loop */
    int i, s;
    s = 0;
    for (i = 0; i < n; i++) s = s + a[i];
    return s;
}

int main(void) {
    int v[3];
    int x;
    int *p = &x;             /* pointer initializer */
    *p = 5;
    v[0] = 10; v[1] = 20; v[2] = 30;
    print_int(sumto(5));     /* 15 */
    putchar('/');
    print_int(classify(2));  /* 22 */
    putchar('/');
    print_int(arrsum(v, 3)); /* 60 (v decays to &v[0]) */
    putchar('/');
    print_int(x);            /* 5  (via the initialized pointer) */
    print_ln();
    return 0;
}
