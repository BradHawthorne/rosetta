program main;
type chrset = set of 'a'..'z';
var s1: chrset;
begin
  s1 := ['b'];
  if 'b' in s1 then writeln('y') else writeln('n')
end.
