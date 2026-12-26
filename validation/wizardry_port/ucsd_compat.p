{ ucsd_compat.p — UCSD-Pascal-compat shim for Rosetta Pascal (ORCA-P).

  Provides wrappers for the UCSD intrinsics commonly used by Apple
  Pascal 1.1 programs (Wizardry, Wasteland, etc.) so that ported
  source can stay textually close to the original.

  This is a validation-and-research unit — implementations are
  intentionally minimal:
   - GOTOXY emits a CON: positioning sequence (fits the Apple IIgs
     console driver under GS/OS).
   - UNITREAD/UNITWRITE return success without touching media; the
     caller must not depend on the buffer contents (this is enough
     for ported game logic that only reads after a real boot would
     have populated the buffer; on validation runs we drive the
     state directly).
   - RELEASE is a no-op (we use the ORCA heap; mark/release is not
     a meaningful concept here).
   - MOVELEFT / MOVERIGHT are ALREADY pciigs runtime built-ins; this
     unit doesn't redeclare them.

  Each routine is documented with its UCSD origin and its status
  (real implementation vs stub).
}

unit ucsd_compat;

interface

  const
    { UCSD I/O result codes — kept for source compatibility with
      callers that test IORESULT after intrinsic calls. }
    IORC_OK         = 0;
    IORC_BADBLOCK   = 1;
    IORC_NOUNIT     = 9;
    IORC_WRTPROT    = 10;
    IORC_NOFILE     = 16;

  procedure GOTOXY(x, y: integer);
    { UCSD: position cursor at column x, row y (0-origin).
      Implementation: emit ESC sequences for the IIgs CON: driver. }

  function KEYPRESS: boolean;
    { UCSD: returns TRUE if a key is available without blocking.
      Stub for validation: always returns FALSE so REPEAT-UNTIL loops
      that wait for input must be driven by the test harness, not by
      idle polling.  Real implementation would call EventAvail. }

  procedure UNITREAD(unit_no, buf_addr, count, block, mode: integer);
    { UCSD: raw sector read from a numbered unit.
      Stub: ignores parameters, sets ucsd_ioresult := IORC_OK. }

  procedure UNITWRITE(unit_no, buf_addr, count, block, mode: integer);
    { UCSD: raw sector write.  Stub like UNITREAD. }

  function UCSD_IORESULT: integer;
    { UCSD's IORESULT intrinsic.  We expose it under a renamed
      identifier to avoid any clash with builtin parsing; the
      translator script rewrites `IORESULT` calls to `UCSD_IORESULT`. }

  procedure RELEASE(mark: integer);
    { UCSD: pop heap back to mark.  No-op under ORCA's NEW/DISPOSE. }

  function MARK: integer;
    { UCSD: snapshot of heap top.  Returns 0 — pair with no-op RELEASE. }

implementation

  var
    last_iorc: integer;

  procedure GOTOXY(x, y: integer);
  begin
    { ESC [ <row> ; <col> H — VT100-style positioning, accepted by the
      IIgs CON: driver in cooked mode.  Convert from 0-origin to
      1-origin for the driver. }
    write(chr(27), '[');
    write(y + 1);
    write(';');
    write(x + 1);
    write('H')
  end;

  function KEYPRESS: boolean;
  begin
    KEYPRESS := false
  end;

  procedure UNITREAD(unit_no, buf_addr, count, block, mode: integer);
  begin
    last_iorc := IORC_OK
  end;

  procedure UNITWRITE(unit_no, buf_addr, count, block, mode: integer);
  begin
    last_iorc := IORC_OK
  end;

  function UCSD_IORESULT: integer;
  begin
    UCSD_IORESULT := last_iorc
  end;

  procedure RELEASE(mark: integer);
  begin
    { intentional no-op }
  end;

  function MARK: integer;
  begin
    MARK := 0
  end;

  { last_iorc relies on BSS zero-init (== IORC_OK).  ORCA-P
    unit-initialization blocks aren't yet implemented in pciigs;
    track on the punch-list. }

end.
