{ Enumerated type test.
  Class = (Fighter, Mage, Cleric, Thief).
  Use ord() to convert to integer; print numeric ord.
  Expected: "f=0,m=1,c=2,t=3\r" }

program main;

type
  CharClass = (Fighter, Mage, Cleric, Thief);

var
  c: CharClass;

begin
  c := Fighter;
  write('f=');
  write(ord(c));
  c := Mage;
  write(',m=');
  write(ord(c));
  c := Cleric;
  write(',c=');
  write(ord(c));
  c := Thief;
  write(',t=');
  writeln(ord(c))
end.
