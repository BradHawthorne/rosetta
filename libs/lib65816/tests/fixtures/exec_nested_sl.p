{ Nested w/ static-link access:
  inner has local 'tally'.  deepest reads/writes tally via SL.
  inner calls deepest twice; main calls inner twice.
  Expected: tally=4 each time, but we want 'tally after 2 deepest calls
  in same inner = 2'.  We print after both inner calls finish.
  Actually each `inner` re-creates a fresh tally, so we print
  the tally captured to a global at end of inner.
  Simpler: each inner call leaves last_tally global = 2 after running deepest twice.
  Expected: "last=2" }

program main;
var last: integer;

procedure inner;
var tally: integer;
  procedure deepest;
  begin
    tally := tally + 1
  end;
begin
  tally := 0;
  deepest;
  deepest;
  last := tally
end;

begin
  last := 99;
  inner;
  write('last=');
  writeln(last)
end.
