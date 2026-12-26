{ Host program that uses a unit with an init block. }
program main;
uses MyUnit;

begin
  MyUnit_init;       { run unit-init explicitly — sets counter := 100 }
  bump;              { counter := 101 }
  bump;              { counter := 102 }
  write('counter='); writeln(counter)
end.
