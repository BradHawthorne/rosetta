{ SET passed by value (not var) — function tests membership. }
program main;

type
  Digits = set of 0..9;

function has5(s: Digits): boolean;
begin
  has5 := 5 in s
end;

var d: Digits;

begin
  d := [1, 3, 5, 7];
  if has5(d) then write('5Y') else write('5N');
  d := [2, 4, 6];
  if has5(d) then writeln(',5Y2') else writeln(',5N2')
end.
