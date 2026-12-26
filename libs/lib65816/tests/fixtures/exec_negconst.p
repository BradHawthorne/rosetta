{ Negative consts and arithmetic edge cases.
  -100 + 50 = -50.  div, mod, abs.
  Expected: "x=-50,d=33,m=2,a=42\r" }
program main;
const NEG = -100;
var
  x, d, m, a: integer;
begin
  x := NEG + 50;
  d := 100 div 3;
  m := 14 mod 4;
  a := abs(-42);
  write('x=');
  write(x);
  write(',d=');
  write(d);
  write(',m=');
  write(m);
  write(',a=');
  writeln(a)
end.
