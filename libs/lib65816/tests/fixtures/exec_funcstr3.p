{ Function returns concat of two literals — no params. }
program main;
var s: string[20];

function ret_concat: string;
begin
  ret_concat := 'hi ' + 'there'
end;

begin
  s := ret_concat;
  writeln(s)
end.
