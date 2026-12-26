program t;
procedure preport(id: integer; v: longint); external;
procedure wdm_sentinel; external;

procedure pc_real_add;
var r: real; n: integer;
begin
  r := 2.5;
  r := r + 4.25;
  n := trunc(r * 100.0);
  preport(14, n)
end;

procedure pc_real_mul;
var r: real; n: integer;
begin
  r := 2.5;
  r := r * 4.0;
  n := trunc(r);
  preport(15, n)
end;

procedure pc_real_div;
var r: real; n: integer;
begin
  r := 10.0;
  r := r / 4.0;
  n := trunc(r * 8.0);
  preport(16, n)
end;

procedure pc_real_compare;
var a, b: real; n: integer;
begin
  a := 2.5;
  b := 4.0;
  if a < b then n := 1 else n := 0;
  preport(17, n)
end;

procedure pc01_real_overrun;
var r: real; guard: integer;
begin
  guard := 1234;
  r := 7.0;
  preport(18, guard)
end;

procedure sane_through_sim_stub;
var r, q: real; guard: integer;
begin
  guard := 1234;
  r := 3.0;
  q := r + 1.0;
  guard := guard + 1;
  preport(19, guard)
end;

begin
  pc_real_add;
  pc_real_mul;
  pc_real_div;
  pc_real_compare;
  pc01_real_overrun;
  sane_through_sim_stub;
  wdm_sentinel;
  while 1 = 1 do ;
end.
