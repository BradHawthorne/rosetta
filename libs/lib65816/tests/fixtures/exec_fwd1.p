{ Forward declaration + mutual recursion test.
  is_even calls is_odd, is_odd calls is_even.
  is_even(4) → true → "yes\r"
  is_even(3) → false → "no\r"
  Expected: "yes,no\r" }

program main;

function is_even(n: integer): boolean; forward;

function is_odd(n: integer): boolean;
begin
  if n = 0 then
    is_odd := false
  else
    is_odd := is_even(n - 1)
end;

function is_even;
begin
  if n = 0 then
    is_even := true
  else
    is_even := is_odd(n - 1)
end;

procedure show(b: boolean);
begin
  if b then write('yes') else write('no')
end;

begin
  show(is_even(4));
  write(',');
  show(is_even(3));
  writeln('')
end.
