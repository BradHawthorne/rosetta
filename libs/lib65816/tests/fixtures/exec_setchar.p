{ Char-set test: count vowels in a string.
  "hello world" has e (in hello), o (in hello), o (in world) = 3 vowels.
  Expected: "vowels=3\r" }

program main;

var
  vowels: set of char;
  i, count: integer;
  s: string[20];

begin
  vowels := ['a', 'e', 'i', 'o', 'u'];
  s := 'hello world';
  count := 0;
  for i := 1 to length(s) do
    if s[i] in vowels then
      count := count + 1;

  write('vowels=');
  writeln(count)
end.
