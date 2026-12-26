{ options.p — console-screen validation fixture (Rosetta Pascal / ORCA-P).

  Parallel port of validation/wizardry_port/options.c — same intent,
  same expected output, different language frontend.

  Exercises: screen clear, multi-line WRITELN output, cursor
  positioning via the ucsd_compat GOTOXY shim, integer formatting,
  and a 512-byte buffer plus scalar globals.  This is a validation
  fixture, not an application; strings are placeholder text.

  Translation notes (UCSD Pascal -> ORCA-P):
    SEGMENT PROCEDURE -> standalone procedure inside a wrapper program
    UNITREAD/UNITWRITE/IORESULT -> ucsd_compat shims (no-ops here)
    GOTOXY -> ucsd_compat wrapper (CON: ESC sequences)
}

program main;
  { Named `main` to satisfy crt0's JSL — crt0 expects the user entry
    point to export the symbol `main` regardless of source filename. }

uses ucsd_compat;

const
  HOMECLR = 12;

var
  IOBUFF: packed array [0..511] of char;
  SERIAL: integer;
  INCHAR: char;

begin
  { The ucsd_compat raw-I/O shims (UNITREAD/UNITWRITE/UCSD_IORESULT)
    are no-ops under validation; a real port would dispatch them to
    GS/OS Read/Write. }

  SERIAL := 12345;  { arbitrary test value }

  write(chr(HOMECLR));

  writeln('ROSETTA TOOLCHAIN VALIDATION FIXTURE');
  writeln('CONSOLE OUTPUT / CURSOR / INTEGER TEST');
  writeln('THIS PROGRAM EXERCISES THE CODE GENER-');
  writeln('ATOR PATHS FOR STRING AND INTEGER I/O');
  writeln('THROUGH THE UCSD-COMPAT SHIM LAYER AND');
  writeln('THE RUNTIME WRITE/WRITELN ENTRY POINTS');
  writeln('IN THE PCIIGS RUNTIME.');

  GOTOXY(0, 12);

  write(' BUILD 1  SER:');
  writeln(SERIAL);
  writeln;
  writeln;

  write('  A)LPHA  B)ETA  C)ONTINUE');

  { Original blocks here on keyboard input.  For validation we just
    hardcode the choice so the program terminates. }
  INCHAR := 'C'
end.
