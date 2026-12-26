* Ledger ASM-05 regression.
*
* Two START blocks with one name used to produce two OMF segments: pass 1
* added both, pass 2 looked one up BY NAME, so both pass-2 bodies wrote into
* whichever was found first and the other segment shipped EMPTY -- silently,
* with exit 0.  This reached the shipped runtime, where `~HALT` was defined
* twice and one segment carried no body and no export (ledger RT-07).
*
* The assembler must now refuse this outright: two segments with one name have
* no legitimate meaning for START/PROC/DATA.  (Re-opening a named SECTION is a
* different thing, handled under ROSETTA_SEG_RESUME.)
        LONGA ON
        LONGI ON
dup     START
        LDA   #$1111
        RTL
        END
dup     START
        LDA   #$2222
        RTL
        END
