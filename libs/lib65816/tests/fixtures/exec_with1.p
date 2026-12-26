{ WITH statement: shorten field accesses for the same record.
  Expected: "name=fred,hp=15\r" }

program main;

type
  Player = record
    hp:  integer;
    str: integer;
    lvl: integer
  end;

var
  p: Player;

begin
  with p do
  begin
    hp := 10;
    str := 18;
    lvl := 1;
    hp := hp + 5
  end;
  write('name=fred,hp=');
  writeln(p.hp)
end.
