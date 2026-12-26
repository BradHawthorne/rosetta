{ exec_bool.p — exercises ~WriteBool path.
  Verifies boolean writes through the runtime.
  Expected output: "TRUE\rFALSE\r". }

program main;
begin
  writeln(true);
  writeln(false);
end.
