{ Function returning string — no concat, just direct assign. }
program main;
var s: string[20];

function ret_lit: string;
begin
  ret_lit := 'hello'
end;

begin
  s := ret_lit;
  writeln(s)
end.
