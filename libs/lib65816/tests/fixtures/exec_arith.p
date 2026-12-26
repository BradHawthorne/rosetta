{ exec_arith.p — exercises arithmetic + control flow.
  Validates more rt.s code paths beyond simple writeln.
  Expected output: "sum=15\r" (1+2+3+4+5). }

program main;
var i, sum: integer;
begin
  sum := 0;
  for i := 1 to 5 do
    sum := sum + i;
  write('sum=');
  write(sum);
  writeln;
end.
