{ SET passed as VAR — procedure adds element. }
program main;

type
  CharSet = set of char;

var
  s: CharSet;

procedure add_vowels(var ss: CharSet);
begin
  ss := ss + ['a', 'e', 'i', 'o', 'u']
end;

begin
  s := ['x', 'y'];
  add_vowels(s);
  if 'a' in s then write('a-yes ') else write('a-no ');
  if 'x' in s then write('x-yes ') else write('x-no ');
  if 'z' in s then writeln('z-yes') else writeln('z-no')
end.
