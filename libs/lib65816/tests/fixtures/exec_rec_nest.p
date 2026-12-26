{ Nested record: outer.inner.field. }
program main;

type
  Inner = record
    a: integer;
    b: integer
  end;

  Outer = record
    n: integer;
    sub: Inner
  end;

var o: Outer;

begin
  o.n := 1;
  o.sub.a := 42;
  o.sub.b := 99;

  write('n=');
  write(o.n);
  write(',a=');
  write(o.sub.a);
  write(',b=');
  writeln(o.sub.b)
end.
