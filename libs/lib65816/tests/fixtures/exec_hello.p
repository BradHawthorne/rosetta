{ exec_hello.p — Pascal hello-world for output capture test
  writeln calls in the runtime go through ~WriteChar → TextTools
  WriteChar (LDX #$180C / JSL $E10000), which the sim's bank-$E1
  trap intercepts and appends to captured_output.  Bridge test
  asserts the captured string. }

program main;
begin
  writeln('hello');
end.
