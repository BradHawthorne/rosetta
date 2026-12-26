* A long ORCA flag expression must retain every term.  This is the exact
* SetEOF dispatch mask shape used by the GS/OS 6.0.1 ProDOS FST.

max_pcnt3      equ $0004
max_class1     equ $0020
path_used      equ $0100
vcr_used       equ $0200
fcr_used       equ $0400
io_used        equ $0800
flush_1st      equ $1000
damage         equ $2000
do_dirty       equ $4000

        DC.W max_pcnt3+max_class1+vcr_used+fcr_used+flush_1st+io_used+damage+do_dirty

