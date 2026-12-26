* Regression fixture for AUDIT_REMEDIATION L-3 tool-write hard-fail test.
*
* Tool output is supported under COMP-03. This valid minimal payload is used
* for a successful write control, followed by a forced filesystem write error
* and an invalid tool-number control. Empty input is not a writer failure.

MAIN    START
        RTL
        END
