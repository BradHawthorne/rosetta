{ Same as arrrec but with only ONE statement after the inner for. }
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
  i: integer;

procedure heal_strongest(var pp: Party; n: integer);
var
  i, j, top: integer;
begin
  for j := 1 to n do
  begin
    top := 1;
    for i := 2 to PartySize do
      if pp[i].str > pp[top].str then top := i;
    pp[top].hp := pp[top].maxhp
  end
end;

begin
  p[1].hp := 15; p[1].maxhp := 20; p[1].str := 5;
  p[2].hp := 20; p[2].maxhp := 25; p[2].str := 18;
  p[3].hp := 15; p[3].maxhp := 18; p[3].str := 8;
  p[4].hp := 20; p[4].maxhp := 22; p[4].str := 12;

  for i := 1 to PartySize do
    p[i].hp := p[i].hp - 5;

  heal_strongest(p, 1);

  write('hp=');
  write(p[1].hp);
  write(',');
  write(p[2].hp);
  write(',');
  write(p[3].hp);
  write(',');
  writeln(p[4].hp)
end.
