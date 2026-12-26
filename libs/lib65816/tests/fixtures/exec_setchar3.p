{ Diagnostic: write each char of "hello world". }
program main;
var
  s: string[20];
  i: integer;
begin
  s := 'hello world';
  for i := 1 to length(s) do
  begin
    write('[');
    write(s[i]);
    write(']')
  end;
  writeln('')
end.
