{ CASE statement test.
  Dispatch on integer 1..4, with 'else' branch.
  Expected: "got=cleric,got=fighter,got=mage,got=other\r" }

program main;

procedure show(c: integer);
begin
  write('got=');
  case c of
    1: write('fighter');
    2: write('cleric');
    3: write('mage');
  else
    write('other')
  end;
  write(',')
end;

begin
  show(2);
  show(1);
  show(3);
  show(99);
  writeln('')
end.
