{ String parameter test: by-value and var.
  upper_inplace modifies var s; reverse takes a value param and returns reverse.
  Expected: "HELLO,olleh\r" }
program main;
var
  s: string[20];
  r: string[20];

procedure upper_inplace(var s: string);
var i: integer;
begin
  for i := 1 to length(s) do
    if (s[i] >= 'a') and (s[i] <= 'z') then
      s[i] := chr(ord(s[i]) - 32)
end;

procedure reverse_into(src: string; var dst: string);
var i, n: integer;
begin
  n := length(src);
  dst[0] := chr(n);  { set length }
  for i := 1 to n do
    dst[n - i + 1] := src[i]
end;

begin
  s := 'hello';
  upper_inplace(s);
  write(s);

  reverse_into('hello', r);
  write(',');
  writeln(r)
end.
