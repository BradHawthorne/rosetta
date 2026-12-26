{ Minimal VAR-array-of-records test:
  proc writes pp[1].hp := 99 directly. }

program main;

type
  Cell = record
    a: integer;
    b: integer
  end;

  Arr = array[1..2] of Cell;

var
  x: Arr;

procedure write1(var pp: Arr);
begin
  pp[1].a := 99
end;

begin
  x[1].a := 5;
  x[1].b := 6;
  x[2].a := 7;
  x[2].b := 8;

  write1(x);

  write('a=');
  writeln(x[1].a)
end.
