{ Long integer mixed-mode arithmetic and comparisons. }
program main;
var
  a: longint;
  b: integer;
  c: longint;
begin
  a := 100000;        { > 16-bit }
  b := 5;
  c := a + b;         { mixed: long + int → long }
  write('c=');
  write(c);

  if a > 50000 then write(',gt') else write(',le');
  if c > 100000 then write(',gtL') else write(',leL');

  a := -1000000;
  if a < 0 then writeln(',neg') else writeln(',pos')
end.
