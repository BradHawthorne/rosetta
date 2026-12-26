{ Ledger PC-15: write(x:w) must right-align in a field of w characters. }
program main;
begin
  write('[');  write(42:6);   write(']');
  write('[');  write(-7:5);   write(']');
  write('[');  write(12345:3); writeln(']')
end.
