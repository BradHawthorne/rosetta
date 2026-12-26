{ Multiple string ops + function calls.  Wizardry-like pattern. }
program main;

function double_str(s: string): string;
begin
  double_str := s + s
end;

function len_of(s: string): integer;
begin
  len_of := length(s)
end;

var
  a, b: string[40];
  n: integer;

begin
  a := 'abc';
  b := double_str(a);            { 'abcabc' }
  n := len_of(b);
  write('b=');
  write(b);
  write(',n=');
  writeln(n)
end.
