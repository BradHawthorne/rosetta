/* charstats.c — parallel C port of charstats.p
 *
 * Exercises struct/field access through the full cciigs+libcg pipeline.
 * Should produce captured output matching the Pascal version. */

#include "ucsd_compat.h"

struct attribs {
    int str;
    int iq;
    int pty;
    int vit;
    int agi;
    int luk;
};

struct pcrec {
    int level;
    int hp;
    int maxhp;
    int armor;
    struct attribs attribs;
};

struct pcrec hero;

int main(void) {
    hero.level     = 5;
    hero.hp        = 28;
    hero.maxhp     = 32;
    hero.armor     = 4;
    hero.attribs.str = 14;
    hero.attribs.iq  = 11;
    hero.attribs.pty = 9;
    hero.attribs.vit = 13;
    hero.attribs.agi = 12;
    hero.attribs.luk = 10;

    print_str("lv=");    print_int(hero.level);
    print_str(" hp=");   print_int(hero.hp);
    print_str("/");      print_int(hero.maxhp);
    print_str(" ac=");   print_int(hero.armor);
    print_ln();
    print_str("str=");   print_int(hero.attribs.str);
    print_str(" iq=");   print_int(hero.attribs.iq);
    print_str(" pty=");  print_int(hero.attribs.pty);
    print_ln();
    print_str("vit=");   print_int(hero.attribs.vit);
    print_str(" agi=");  print_int(hero.attribs.agi);
    print_str(" luk=");  print_int(hero.attribs.luk);
    print_ln();
    return 0;
}
