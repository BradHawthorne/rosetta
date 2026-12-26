{ DP-stress regression for crt0 normalization + ~NEW PHD/TCD wrap.

  Calls new() from inside a procedure with a large local frame so
  DP at the moment of ~NEW entry is far from $0000.  Pre-crt0-fix:
  GS/OS launcher's residual DP plus the deep frame could collide
  with rt.s's private _handle DP offset (label & $FF), producing
  identical pointers for distinct new() calls.

  Same bug class fixed in ~malloc this session.

  Expected: "a=11,b=22,c=33,distinct=1\r" }

program main;

type
  IntPtr = ^integer;

procedure deep_alloc;
var
  pad: array[1..200] of integer;   { 400-byte frame — DP pushed }
  a, b, c: IntPtr;
  i: integer;
  distinct: integer;
begin
  for i := 1 to 200 do pad[i] := i;   { keep pad live }
  new(a);
  new(b);
  new(c);
  a^ := 11;
  b^ := 22;
  c^ := 33;
  { distinctness check via pointer-cast comparison }
  distinct := 1;
  if (a = b) or (a = c) or (b = c) then distinct := 0;
  write('a=');  write(a^);
  write(',b='); write(b^);
  write(',c='); write(c^);
  write(',distinct=');
  writeln(distinct);
  dispose(a);
  dispose(b);
  dispose(c);
  { suppress unused-pad warning }
  if pad[1] = 0 then write('')
end;

begin
  deep_alloc
end.
