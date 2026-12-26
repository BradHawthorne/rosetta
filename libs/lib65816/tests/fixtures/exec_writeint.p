{ exec_writeint.p — exercises ~WriteInt + ~WriteString + ~WriteLn
  Verifies multiple rt.s functions run end-to-end through the
  bank-$E1 trap.  Output should be "ans=42\r". }

program main;
begin
  write('ans=');
  write(42);
  writeln;
end.
