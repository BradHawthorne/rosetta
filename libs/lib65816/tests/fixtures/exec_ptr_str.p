{ Pointer to string. }
program main;

type
  StrPtr = ^string;

var
  p: StrPtr;
  s: string[20];

begin
  s := 'hello world';
  p := @s;
  writeln(p^)
end.
