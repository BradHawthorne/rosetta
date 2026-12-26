{ exec_nested.p — exercises nested-procedure codegen.
  `inner` contains `deepest`.  `inner` body calls `deepest`.
  `deepest` increments the global `outer`.
  Main calls inner twice (so deepest runs twice), starting outer=5.
  Expected: "outer=7\r". }

program main;
var outer: integer;

procedure inner;
  procedure deepest;
  begin
    outer := outer + 1
  end;
begin
  deepest
end;

begin
  outer := 5;
  inner;
  inner;
  write('outer=');
  writeln(outer)
end.
