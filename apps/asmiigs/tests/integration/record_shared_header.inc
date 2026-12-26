* Ledger ASM-09: a template header included by more than one module.
* Every module that includes this used to export the whole set of member
* offsets, so linking two of them emitted the set twice -- and when two
* definitions disagreed the linker silently kept one (LNK-06).
IOREC   record 0
        org   $10
ioBase  ds.w  1
ioLen   ds.w  1
ioFlags ds.b  1
ioEnd   equ   *
        endr
