{ Array of strings: index, modify, read.  Wizardry-like roster. }
program main;

const N = 3;

type
  NameList = array[1..N] of string[10];

var
  names: NameList;
  i: integer;

begin
  names[1] := 'alice';
  names[2] := 'bob';
  names[3] := 'carol';

  for i := 1 to N do
  begin
    write(names[i]);
    write(' ')
  end;
  writeln('')
end.
