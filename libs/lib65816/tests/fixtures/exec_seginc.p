(* Phase 11 -- $I include directive + SEGMENT PROCEDURE / FUNCTION
   keyword acceptance.  Required to compile real UCSD/Apple Pascal
   source trees (Wizardry I, Sundog, GS/OS Pascal sources that use
   separate-file overlays).

   Borland-style and UCSD-style include forms both work; this
   fixture exercises the Borland form via dollar-I in {-braces.
   See validation/wizardry_port_notes.md for the UCSD case.

   Search order for include files:
     1) as-is (absolute or cwd-relative)
     2) directory of the current source frame
     3) each -I directory (same flag used for sym lookup)

   UCSD volume prefixes (XXX:NAME) are stripped automatically;
   extensions are tried in order: as-is, .TEXT.txt, .text.txt,
   .TEXT, .text, .pas, .PAS, .p, .P, .pii, .PII, .inc, .INC.

   Expected output: "incOK n=42" plus a trailing carriage return. *)

program main;

{$I exec_seginc_body.inc}

var n: integer;

begin
  greet;
  n := addsegf(7);
  writeln(' n=', n)
end.
