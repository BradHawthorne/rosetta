{ 3-level nested static-link chain.
  outer (level 1) declares 'a'.
  middle (level 2) declares 'b'.
  inner  (level 3) reads outer.a (2 hops up) and middle.b (1 hop up),
    writes outer.a := outer.a + 1, middle.b := middle.b + 10.
  Expected: a=2, b=21 after one outer call. }

program main;
var globA, globB: integer;

procedure outer;
var a: integer;
  procedure middle;
  var b: integer;
    procedure inner;
    begin
      a := a + 1;
      b := b + 10
    end;
  begin
    b := 11;
    inner;
    globB := b
  end;
begin
  a := 1;
  middle;
  globA := a
end;

begin
  globA := 99;
  globB := 99;
  outer;
  write('a=');
  write(globA);
  write(',b=');
  writeln(globB)
end.
