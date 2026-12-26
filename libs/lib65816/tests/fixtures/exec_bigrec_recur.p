{ Recursive big-record return: each level builds a record from a smaller one. }
program main;

type
  Triple = record
    a: integer;
    b: integer;
    c: integer
  end;

function build(n: integer): Triple;
var t: Triple;
    sub: Triple;
begin
  if n <= 1 then begin
    t.a := 1;
    t.b := 1;
    t.c := 1;
    build := t
  end else begin
    sub := build(n - 1);
    t.a := sub.a + n;
    t.b := sub.b * 2;
    t.c := sub.c + sub.a;
    build := t
  end
end;

var r: Triple;

begin
  r := build(4);
  (* build(1) = (1,1,1)
     build(2) = (1+2=3, 1*2=2, 1+1=2)
     build(3) = (3+3=6, 2*2=4, 2+3=5)
     build(4) = (6+4=10, 4*2=8, 5+6=11) *)
  write('a='); write(r.a);
  write(',b='); write(r.b);
  write(',c='); writeln(r.c)
end.
