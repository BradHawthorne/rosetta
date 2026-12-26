{ Test if string assignment from literal works. }
program main;
var
  s: string[20];
begin
  s := 'hello';
  write('len=');
  write(length(s));
  write(',[');
  write(s);
  writeln(']')
end.
