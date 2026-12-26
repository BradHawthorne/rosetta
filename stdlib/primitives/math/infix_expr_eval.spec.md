ALGORITHM — evaluate an infix expression of hex/decimal numbers joined by +,-,*,/,% (modulus), terminated by '='. The parse anchors at the RIGHTMOST '=' that is not the final character (so a prior result can seed the next command without retyping). All operators are equal precedence, folded strictly LEFT-TO-RIGHT (no precedence climbing) into a 32-bit accumulator; overflow is ignored (wraps mod 2^32). Numbers: a leading '$' or nothing = hex (via radix_parse base 16); a leading +/- = decimal (negatives are 32-bit two's-complement). RESULT RADIX is inferred from the form: a lone hex number prints DECIMAL (a hex->dec convert); a lone decimal prints HEX; a mixed/multi-term expression with any hex prints HEX, all-decimal prints decimal.

DATA MODEL — a 32-bit running accumulator (AL/AH/AB+T1); a pending-operator byte; flags {sawHex, sawDec, multiTerm} that drive the output-radix decision. Input = the command line up to '='.

INVARIANTS: (a) left-to-right equal precedence — '2+3*4' = 20, not 14 (documented). (b) the anchor is the rightmost NON-FINAL '=' (a trailing '=' means 'evaluate', an interior '=' means 'use the result-of-the-left as the command's address argument'). (c) overflow wraps silently to 32 bits. (d) the output radix is a function of the input number forms, not a fixed mode.

EVIDENCE — the evaluator's own banner comment fully specifies the operator set, precedence, two's-complement-negatives, overflow-wrap, and the auto-radix output rule (read verbatim). The rightmost-'=' anchor is in Parser @findStart.

PROVENANCE — GSBug expression evaluator (Mensch/DAL). (occ. 1)
