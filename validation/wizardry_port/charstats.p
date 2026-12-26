{ charstats.p — synthetic port exercising record/field access.
  Wizardry's whole data model is records (TCHAR for player, TENEMY for
  monster, etc.).  OPTIONS didn't touch records; this port does, with
  a simplified character-stat record loosely modeled on Wizardry I's
  TCHAR.

  Prints character stats so the test can verify field access works
  through the full pipeline. }

program main;

uses ucsd_compat;

type
  attribs = record
    str  : integer;
    iq   : integer;
    pty  : integer;
    vit  : integer;
    agi  : integer;
    luk  : integer;
  end;

  pcrec = record
    level    : integer;
    hp       : integer;
    maxhp    : integer;
    armor    : integer;
    attribs  : attribs;
  end;

var
  hero: pcrec;

begin
  hero.level     := 5;
  hero.hp        := 28;
  hero.maxhp     := 32;
  hero.armor     := 4;
  hero.attribs.str := 14;
  hero.attribs.iq  := 11;
  hero.attribs.pty := 9;
  hero.attribs.vit := 13;
  hero.attribs.agi := 12;
  hero.attribs.luk := 10;

  write('lv=');     write(hero.level);
  write(' hp=');    write(hero.hp);
  write('/');       write(hero.maxhp);
  write(' ac=');    write(hero.armor);
  writeln;
  write('str=');    write(hero.attribs.str);
  write(' iq=');    write(hero.attribs.iq);
  write(' pty=');   write(hero.attribs.pty);
  writeln;
  write('vit=');    write(hero.attribs.vit);
  write(' agi=');   write(hero.attribs.agi);
  write(' luk=');   write(hero.attribs.luk);
  writeln
end.
