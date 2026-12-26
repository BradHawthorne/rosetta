{ exec_strcmp.p — exercises ~SCMP (string compare).
  Tests both equal and unequal cases to catch the previous
  fake-pass where two garbage-equivalent dereferences both gave
  the same garbage and trivially compared equal.
  Expected: "eq\rne\r". }

program main;
var s1, s2, s3: string[10];
begin
  s1 := 'hello';
  s2 := 'hello';
  s3 := 'world';
  if s1 = s2 then writeln('eq')
             else writeln('NEEQ');
  if s1 = s3 then writeln('EQNE')
             else writeln('ne')
end.
