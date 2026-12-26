{ Test by-value string param. }
program main;
var s: string[20];

procedure show(t: string);
begin
  write('len=');
  write(length(t));
  write(',[');
  write(t);
  writeln(']')
end;

begin
  s := 'hi';
  show(s);
  show('test')
end.
