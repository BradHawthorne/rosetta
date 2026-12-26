{ classbonus.p — exercises enums + CASE statement + user fn returning value.
  Models Wizardry's class-based attribute bonuses (TCLASS = (FIGHTER, MAGE,
  PRIEST, THIEF, BISHOP, SAMURAI, LORD, NINJA) — abbreviated to 4 here). }

program main;

uses ucsd_compat;

type
  tclass = (FIGHTER, MAGE, PRIEST, THIEF);

function bonus(c: tclass): integer;
begin
  case c of
    FIGHTER: bonus := 5;
    MAGE:    bonus := 1;
    PRIEST:  bonus := 3;
    THIEF:   bonus := 2
  end
end;

begin
  write('F=');  write(bonus(FIGHTER));
  write(' M='); write(bonus(MAGE));
  write(' P='); write(bonus(PRIEST));
  write(' T='); write(bonus(THIEF));
  writeln
end.
