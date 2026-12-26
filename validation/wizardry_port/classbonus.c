/* classbonus.c — parallel C port of classbonus.p.
 * Exercises enums + switch + user fn returning int. */

#include "ucsd_compat.h"

typedef enum { FIGHTER, MAGE, PRIEST, THIEF } tclass;

int bonus(tclass c) {
    switch (c) {
        case FIGHTER: return 5;
        case MAGE:    return 1;
        case PRIEST:  return 3;
        case THIEF:   return 2;
    }
    return 0;
}

int main(void) {
    print_str("F=");  print_int(bonus(FIGHTER));
    print_str(" M="); print_int(bonus(MAGE));
    print_str(" P="); print_int(bonus(PRIEST));
    print_str(" T="); print_int(bonus(THIEF));
    print_ln();
    return 0;
}
