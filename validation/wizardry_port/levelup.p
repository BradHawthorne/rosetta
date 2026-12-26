{ levelup.p — exercises VAR parameter (pass-by-reference) +
  record field write through it.  Models the Wizardry pattern of
  PROCEDURE LevelUp(VAR ch: TCHAR) modifying party-member state. }

program main;

uses ucsd_compat;

type
  pcrec = record
    level: integer;
    hp:    integer;
    maxhp: integer;
  end;

var
  hero: pcrec;

procedure LevelUp(var ch: pcrec);
begin
  ch.level := ch.level + 1;
  ch.maxhp := ch.maxhp + 8;
  ch.hp    := ch.maxhp
end;

begin
  hero.level := 5;
  hero.hp    := 20;
  hero.maxhp := 32;
  LevelUp(hero);
  write('lv=');   write(hero.level);
  write(' hp=');  write(hero.hp);
  write('/');     write(hero.maxhp);
  writeln
end.
