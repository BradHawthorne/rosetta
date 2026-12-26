{ Test const string assignment. }
program main;
const T = 'hello';
var s: string[20];
begin
  s := T;
  write('len=');
  write(length(s));
  write(',[');
  write(s);
  writeln(']')
end.
