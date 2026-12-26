{ Enum used as CASE labels and array indices.
  Stat[c] = base str by class.  Then case dispatch on class for name.
  Expected: "Mage:str=10\r" }

program main;

type
  CharClass = (Fighter, Mage, Cleric, Thief);
  ClassStats = array[Fighter..Thief] of integer;

var
  baseStr: ClassStats;
  c: CharClass;

begin
  baseStr[Fighter] := 18;
  baseStr[Mage]    := 10;
  baseStr[Cleric]  := 14;
  baseStr[Thief]   := 12;

  c := Mage;

  case c of
    Fighter: write('Fighter');
    Mage:    write('Mage');
    Cleric:  write('Cleric');
    Thief:   write('Thief')
  end;

  write(':str=');
  writeln(baseStr[c])
end.
