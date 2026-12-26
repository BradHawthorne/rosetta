{ Trace points to see what's happening with VAR-array + for loop. }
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
  write('IN ');
  for j := 1 to n do
  begin
    write('iter ');
    write(j);
    write(' v=');
    writeln(pp[2].maxhp);
    pp[2].hp := pp[2].maxhp
  end;
  write('OUT')
end;

begin
  p[1].hp := 15; p[1].maxhp := 20; p[1].str := 5;
  p[2].hp := 10; p[2].maxhp := 25; p[2].str := 18;
  p[3].hp := 15; p[3].maxhp := 18; p[3].str := 8;
  p[4].hp := 20; p[4].maxhp := 22; p[4].str := 12;

  heal2(p, 1);
  writeln('');

  write('hp=');
  writeln(p[2].hp)
end.
