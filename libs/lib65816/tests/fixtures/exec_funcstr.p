{ Function returning a string. }
program main;
var s: string[20];

function greet(who: string): string;
begin
  greet := 'hi ' + who
end;

begin
  s := greet('there');
  writeln(s)
end.
