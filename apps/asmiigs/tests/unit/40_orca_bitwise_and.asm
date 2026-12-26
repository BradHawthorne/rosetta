* ORCA/M spells bitwise AND as **.  It must be recognized before the single
* asterisk multiplication operator (and must never consume * as current PC).

        DC.B    $FFF4**$FF
        DC.B    $A5**$0F
        DC.W    $1234**$0FF0

