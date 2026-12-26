{ Function returning a 6-byte record (3 fields). }
program main;

type
  Triple = record
    a: integer;
    b: integer;
    c: integer
  end;

function make(x, y, z: integer): Triple;
var t: Triple;
begin
  t.a := x;
  t.b := y;
  t.c := z;
  make := t
end;

var r: Triple;

begin
  r := make(7, 11, 13);
  write('a=');  write(r.a);
  write(',b='); write(r.b);
  write(',c='); writeln(r.c)
end.
