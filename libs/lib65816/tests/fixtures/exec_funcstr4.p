{ Function returns its string param directly. }
program main;
var s: string[20];

function ret_param(who: string): string;
begin
  ret_param := who
end;

begin
  s := ret_param('there');
  writeln(s)
end.
