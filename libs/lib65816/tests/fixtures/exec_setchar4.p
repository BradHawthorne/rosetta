{ Test write(char_literal) and ord(char_var). }
program main;
var
  ch: char;
  s: string[20];
  i: integer;
begin
  s := 'hello world';
  write('lit:');
  write('a');     { literal 'a' }
  write('b');
  ch := 'c';
  write(',var:');
  write(ch);
  write(',s[1]ord=');
  write(ord(s[1]));
  write(',s[2]ord=');
  write(ord(s[2]));
  writeln('')
end.
