{ exec_longint.p — exercises ~WriteLong (32-bit signed integer output).
  Verifies that pciigs `longint` type round-trips through writeln to
  the captured output via the rt.s long-decimal-conversion path. }

program main;
var x: longint;
begin
  x := 1000000;
  write('x=');
  writeln(x)
end.
