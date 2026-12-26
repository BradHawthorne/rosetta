program main;
{ Regression guard for the 1-byte-scalar store/load bug (libcg PC_SRO/PC_STR/
  PC_LDO/PC_LOD). A char occupies a single byte slot; a 16-bit STA/LDA would
  spill into / read from the adjacent variable. Here `c := 'A'` must leave the
  neighbouring integer `k` intact, and the char-controlled for-loop must not
  clobber `m` on each iteration.
  Pre-fix output: "A/0/1".  Correct output: "A/99/5". }
var
  c:  char;
  k:  integer;
  c2: char;
  m:  integer;
begin
  k := 99;
  c := 'A';                 { 16-bit store must not zero k's low byte }
  m := 0;
  for c2 := 'a' to 'e' do
    m := m + 1;             { c2 store each pass must not reset m }
  write(c);  write('/');
  write(k);  write('/');
  write(m);  writeln;
end.
