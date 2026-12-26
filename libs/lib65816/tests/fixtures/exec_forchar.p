{ FOR with char loop variable: print 'A'..'F'.
  Expected: "ABCDEF\r" }
program main;
var c: char;
begin
  for c := 'A' to 'F' do
    write(c);
  writeln('')
end.
