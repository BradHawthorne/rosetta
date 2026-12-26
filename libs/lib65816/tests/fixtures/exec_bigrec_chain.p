{ Chained big-record operations:
  - function returns a record;
  - record passed to a procedure by VAR (mutates);
  - record passed by value (read-only);
  - function consumes the modified record and returns another.
}
program main;

type
  Box = record
    w: integer;
    h: integer;
    d: integer
  end;

function makeBox(a, b, c: integer): Box;
var t: Box;
begin
  t.w := a; t.h := b; t.d := c;
  makeBox := t
end;

procedure doubleBox(var bx: Box);
begin
  bx.w := bx.w * 2;
  bx.h := bx.h * 2;
  bx.d := bx.d * 2
end;

function volume(bx: Box): integer;
begin
  volume := bx.w * bx.h * bx.d
end;

var b: Box;

begin
  b := makeBox(2, 3, 4);
  write('w='); write(b.w);
  write(',v='); write(volume(b));
  doubleBox(b);
  write(',w2='); write(b.w);
  write(',v2='); writeln(volume(b))
end.
