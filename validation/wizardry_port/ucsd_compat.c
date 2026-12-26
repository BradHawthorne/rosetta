/* ucsd_compat.c — UCSD-Pascal compat shim, C edition.
 *
 * Pairs with ucsd_compat.h.  Mirrors the Pascal ucsd_compat.p so the
 * Pascal-port and C-port of Wizardry source produce equivalent output.
 *
 * Validation discipline:
 *   - GOTOXY emits ESC[<row>;<col>H — compatible with the IIgs CON:
 *     driver and harmless when captured (the trap just records bytes).
 *   - UNITREAD/UNITWRITE are no-ops that set last_iorc=0.  Real ports
 *     would dispatch to GS/OS Read/Write.
 *   - RELEASE / MARK are no-ops (ORCA heap doesn't have UCSD's
 *     stack-like mark/release).
 */

#include "ucsd_compat.h"

static int last_iorc;

void print_str(char *s) {
    while (*s) {
        putchar((int)(unsigned char)*s);
        s++;
    }
}

void gotoxy(int x, int y) {
    /* ESC [ <row> ; <col> H — VT100-style, accepted by IIgs CON: */
    putchar(27);
    putchar('[');
    print_int(y + 1);
    putchar(';');
    print_int(x + 1);
    putchar('H');
}

int keypress(void) {
    return 0;
}

void unitread(int unit_no, int buf_addr, int count, int block, int mode) {
    last_iorc = 0;
}

void unitwrite(int unit_no, int buf_addr, int count, int block, int mode) {
    last_iorc = 0;
}

int ucsd_ioresult(void) {
    return last_iorc;
}

void release(int mark) {
    /* no-op */
}

int mark(void) {
    return 0;
}
