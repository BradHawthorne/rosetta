{ Array of records: party of 4 characters with HP healed.
  Each character takes 5 damage, then strongest 2 heal back to full.
  Expected: "char1=10,char2=20,char3=15,char4=20\r" }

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
    pp[top].hp := pp[top].maxhp;
    pp[top].str := -1
  end
end;

begin
  p[1].hp := 15; p[1].maxhp := 20; p[1].str := 5;
  p[2].hp := 20; p[2].maxhp := 25; p[2].str := 18;
  p[3].hp := 15; p[3].maxhp := 18; p[3].str := 8;
  p[4].hp := 20; p[4].maxhp := 22; p[4].str := 12;

  { take 5 damage each }
  for i := 1 to PartySize do
    p[i].hp := p[i].hp - 5;
  { now: 10, 15, 10, 15 }

  { heal strongest 2 (str=18 i=2, then str=12 i=4) — they go to maxhp }
  heal_strongest(p, 2);

  { restore str values for output stability — leave; print HPs }
  write('char1=');
  write(p[1].hp);
  write(',char2=');
  write(p[2].hp);
  write(',char3=');
  write(p[3].hp);
  write(',char4=');
  writeln(p[4].hp)
end.
