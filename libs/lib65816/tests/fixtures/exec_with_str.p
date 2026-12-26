{ WITH on record-with-string-field. }
program main;

type
  Hero = record
    name: string[10];
    hp:   integer
  end;

var p: Hero;

begin
  with p do
  begin
    name := 'fred';
    hp := 42
  end;

  with p do
  begin
    write(name);
    write('/');
    writeln(hp)
  end
end.
