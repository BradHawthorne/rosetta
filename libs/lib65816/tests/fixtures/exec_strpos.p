{ exec_strpos.p — exercises ~POS (substring search).
  pos('llo', 'hello world') returns 3 (1-based index of substring).
  Surfaced two bugs:
   - libcg emitted hex bytes as `I1'%02X'` ($0B → "0B") which
     asmiigs interpreted as binary prefix `0B...`, returning 0.
     Fixed by emitting `$%02X` (with `$` prefix).
   - rt.s ~POS used the same DP-indirect-with-abs-storage anti-
     pattern as the other rt.s functions; fixed with PHD/TCD wrap.
  Expected: "p=3\r". }

program main;
var p: integer;
begin
  p := pos('llo', 'hello world');
  write('p='); writeln(p)
end.
