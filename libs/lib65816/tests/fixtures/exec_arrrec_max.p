{ Find max value in VAR-array via inner for loop.  Set arr[max].a := 99. }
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

procedure setMax(var pp: Arr);
var
  i, top: integer;
begin
  top := 1;
  for i := 2 to N do
    if pp[i].b > pp[top].b then top := i;
  pp[top].a := 99
end;

begin
  x[1].a := 1; x[1].b := 5;
  x[2].a := 2; x[2].b := 10;
  x[3].a := 3; x[3].b := 25;   { max here, top should = 3 }
  x[4].a := 4; x[4].b := 8;

  setMax(x);

  { x[3].a should now be 99 }
  write('a3=');
  writeln(x[3].a)
end.
