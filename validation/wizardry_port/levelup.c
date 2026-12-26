/* levelup.c — parallel C port of levelup.p.
 * Exercises pointer-to-struct param (C equivalent of Pascal VAR param). */

#include "ucsd_compat.h"

struct pcrec {
    int level;
    int hp;
    int maxhp;
};

struct pcrec hero;

void LevelUp(struct pcrec *ch) {
    ch->level = ch->level + 1;
    ch->maxhp = ch->maxhp + 8;
    ch->hp    = ch->maxhp;
}

int main(void) {
    hero.level = 5;
    hero.hp    = 20;
    hero.maxhp = 32;
    LevelUp(&hero);
    print_str("lv=");   print_int(hero.level);
    print_str(" hp=");  print_int(hero.hp);
    print_str("/");     print_int(hero.maxhp);
    print_ln();
    return 0;
}
