{ Function returning a record (typically not allowed in standard Pascal,
  but ORCA-P/Borland support it).  If unsupported, expected error.
  Otherwise expected: "x=3,y=4\r" }
program main;
type
  Point = record
    x, y: integer
  end;

var p: Point;

function makept(a, b: integer): Point;
begin
  makept.x := a;
  makept.y := b
end;

begin
  p := makept(3, 4);
  write('x=');
  write(p.x);
  write(',y=');
  writeln(p.y)
end.
