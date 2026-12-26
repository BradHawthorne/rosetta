/* options.c — console-screen validation fixture (Rosetta C).
 *
 * Parallel port of validation/wizardry_port/options.p — same intent,
 * same expected output, different language frontend.  When both this
 * and options.p compile and produce matching captured output, the
 * shared libcg backend is doing the right thing for both.
 *
 * Exercises: screen clear, multi-line string output, cursor
 * positioning (gotoxy), integer formatting, and a 512-byte buffer
 * plus scalar globals.  This is a validation fixture, not an
 * application; strings are placeholder text.
 */

#include "ucsd_compat.h"

#define HOMECLR 12

char IOBUFF[512];
int  SERIAL;
char INCHAR;

int main(void) {
    /* The ucsd_compat raw-I/O shims (unitread/unitwrite/ucsd_ioresult)
       are no-ops under validation; a real port would dispatch them to
       GS/OS Read/Write. */

    SERIAL = 12345;  /* arbitrary test value */

    putchar(HOMECLR);

    print_str("ROSETTA TOOLCHAIN VALIDATION FIXTURE");   print_ln();
    print_str("CONSOLE OUTPUT / CURSOR / INTEGER TEST");  print_ln();
    print_str("THIS PROGRAM EXERCISES THE CODE GENER-");  print_ln();
    print_str("ATOR PATHS FOR STRING AND INTEGER I/O");   print_ln();
    print_str("THROUGH THE UCSD-COMPAT SHIM LAYER AND");  print_ln();
    print_str("THE RUNTIME BRIDGE ENTRY POINTS DEFINED");  print_ln();
    print_str("IN C_BRIDGE.S.");                          print_ln();

    gotoxy(0, 12);

    print_str(" BUILD 1  SER:");
    print_int(SERIAL); print_ln();
    print_ln();
    print_ln();

    print_str("  A)LPHA  B)ETA  C)ONTINUE");

    /* Original blocks on keyboard; for validation, hardcode and exit. */
    INCHAR = 'C';
    return 0;
}
