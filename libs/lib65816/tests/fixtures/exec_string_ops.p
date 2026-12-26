{ Pascal string/memory operations exercised under a deep-frame stress.
  Validates Phase 1 batch 2 wraps for ~INSERT / ~DELETE / ~FILLCHAR /
  ~MOVELEFT / ~MOVERIGHT.

  Phase 9b follow-up: ~INSERT's shift-right loop was destroying the
  loaded byte before storing it (TYA between LDA dst[i] and STA dst[i+slen]
  overwrote A with the index value).  Fix: PHA/PLA preserves the byte
  across the index computation.

  Expected: "ins=heXYZllo,del=hlo,fill=AAAAA,ml=DCBA,mr=ABCD\r" }

program main;

procedure deep_strops;
var
  pad: array[1..150] of integer;   { 300-byte frame — DP pushed }
  s: string[20];
  buf: packed array[1..5] of char;
  src, dst: packed array[1..4] of char;
  i: integer;
begin
  for i := 1 to 150 do pad[i] := i;  { keep pad live }

  { insert: 'hello' + insert('XYZ', 3) = 'heXYZllo' }
  s := 'hello';
  insert('XYZ', s, 3);
  write('ins='); write(s); write(',');

  { delete: 'hello' minus chars 2..3 = 'hlo' }
  s := 'hello';
  delete(s, 2, 2);
  write('del='); write(s); write(',');

  { fillchar: fill 5 bytes with 'A' }
  fillchar(buf, 5, 'A');
  write('fill=');
  for i := 1 to 5 do write(buf[i]);
  write(',');

  { moveleft: forward copy 'DCBA' }
  src[1] := 'D'; src[2] := 'C'; src[3] := 'B'; src[4] := 'A';
  moveleft(src, dst, 4);
  write('ml=');
  for i := 1 to 4 do write(dst[i]);
  write(',');

  { moveright: backward-safe copy 'ABCD' }
  src[1] := 'A'; src[2] := 'B'; src[3] := 'C'; src[4] := 'D';
  moveright(src, dst, 4);
  write('mr=');
  for i := 1 to 4 do write(dst[i]);
  writeln;

  if pad[1] = 0 then write('')   { suppress unused warning }
end;

begin
  deep_strops
end.
