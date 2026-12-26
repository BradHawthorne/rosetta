{ Function returning a SET. }
program main;

type
  Digits = set of 0..9;

var d: Digits;

function evens: Digits;
begin
  evens := [0, 2, 4, 6, 8]
end;

begin
  d := evens;
  if 4 in d then write('4Y') else write('4N');
  if 5 in d then writeln(',5Y') else writeln(',5N')
end.
