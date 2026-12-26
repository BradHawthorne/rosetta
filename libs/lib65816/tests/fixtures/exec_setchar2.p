{ Diagnose setchar issue. }
program main;

var
  vowels: set of char;
  i, count: integer;
  s: string[20];
  ch: char;

begin
  vowels := ['a', 'e', 'i', 'o', 'u'];
  s := 'hello world';

  write('len=');
  write(length(s));

  ch := 'e';
  write(',ein=');
  if ch in vowels then write('Y') else write('N');

  ch := s[2];
  write(',s[2]=');
  write(ch);
  write(',s[2]in=');
  if ch in vowels then write('Y') else write('N');

  count := 0;
  for i := 1 to length(s) do
    if s[i] in vowels then
      count := count + 1;

  write(',count=');
  writeln(count)
end.
