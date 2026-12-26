{ Intermediate VAR-array probe with FOR loop and conditional. }
program main;

const N = 4;

type
  Cell = record
    a: integer;
    b: integer
  end;

  Arr = array[1..N] of Cell;

var
  x: Arr;
  i: integer;

procedure update(var pp: Arr);
var
  i: integer;
begin
  for i := 1 to N do
    if pp[i].b > 10 then
      pp[i].a := pp[i].b
end;

begin
  for i := 1 to N do
  begin
    x[i].a := 0;
    x[i].b := i * 5    { 5, 10, 15, 20 }
  end;

  update(x);

  { x[1].b=5 (skip), x[2].b=10 (skip, since not > 10), x[3].b=15 (set a=15), x[4].b=20 (set a=20) }
  write('a=');
  write(x[1].a);
  write(',');
  write(x[2].a);
  write(',');
  write(x[3].a);
  write(',');
  writeln(x[4].a)
end.
