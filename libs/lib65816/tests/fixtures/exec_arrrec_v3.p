{ Outer for + direct write (no inner for, no top variable). }
program main;

const PartySize = 4;

type
  Character = record
    hp:    integer;
    maxhp: integer;
    str:   integer
  end;

  Party = array[1..PartySize] of Character;

var
  p: Party;

procedure heal2(var pp: Party; n: integer);
var
  j: integer;
begin
  for j := 1 to n do
    pp[2].hp := pp[2].maxhp
end;

begin
  p[1].hp := 15; p[1].maxhp := 20; p[1].str := 5;
  p[2].hp := 10; p[2].maxhp := 25; p[2].str := 18;
  p[3].hp := 15; p[3].maxhp := 18; p[3].str := 8;
  p[4].hp := 20; p[4].maxhp := 22; p[4].str := 12;

  heal2(p, 1);

  write('hp=');
  writeln(p[2].hp)
end.
