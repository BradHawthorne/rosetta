{ String comparison in if-then. }
program main;
var
  a, b: string[20];
begin
  a := 'apple';
  b := 'banana';
  if a < b then write('a<b ') else write('a>=b ');
  if a = a then write('a=a ') else write('a<>a ');
  if a <> b then write('a<>b') else write('a=b');
  writeln('')
end.
