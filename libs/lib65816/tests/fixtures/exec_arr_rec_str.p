{ Array of records with string field — Wizardry party. }
program main;

const N = 3;

type
  Hero = record
    name: string[10];
    hp:   integer
  end;

  Party = array[1..N] of Hero;

var
  p: Party;
  i: integer;

begin
  p[1].name := 'fred'; p[1].hp := 10;
  p[2].name := 'wilma'; p[2].hp := 20;
  p[3].name := 'barney'; p[3].hp := 15;

  for i := 1 to N do
  begin
    write(p[i].name);
    write(':');
    write(p[i].hp);
    write(' ')
  end;
  writeln('')
end.
