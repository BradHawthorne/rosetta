{ Record-with-fields test.
  player record: name (string[8]), hp, str, lvl (integers).
  Initialize, modify field, read back.
  Expected: "fred:hp=10,str=15,lvl=2\r" }

program main;
type
  Player = record
    hp:  integer;
    str: integer;
    lvl: integer
  end;

var p: Player;

begin
  p.hp := 5;
  p.str := 15;
  p.lvl := 1;
  p.hp := p.hp + 5;
  p.lvl := p.lvl + 1;
  write('fred:hp=');
  write(p.hp);
  write(',str=');
  write(p.str);
  write(',lvl=');
  writeln(p.lvl)
end.
