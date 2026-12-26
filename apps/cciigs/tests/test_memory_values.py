#!/usr/bin/env python3
"""C memory built-ins accept size_t values without changing the caller's stack."""
import sys
import test_builtin_values as values


def memory_case(name, declarations, body, asserts, allow_writes=()):
    # allow_writes: the buffers a case writes beyond its asserted bytes,
    # declared for value_harness's write footprint (ledger LOOPX-03)
    return {"name": name, "lang": "c", "runtime": True,
            "src": declarations + "\nvoid main(void) { " + body + " }",
            "asserts": asserts, "allow_writes": list(allow_writes)}


values.CASES = [
    memory_case("malloc_size_t", "void *malloc(unsigned long);",
                "char *p=malloc(65537L); char *q=malloc(1L); "
                "*(volatile unsigned long*)VH_RESULT=(unsigned long)q-(unsigned long)p;",
                [(values.RES,32,65537)]),
    memory_case("malloc_word_count", "void *malloc(unsigned int);",
                "char *p=malloc(4); *p=65; *(volatile int*)VH_RESULT=(*p==65);",
                [(values.RES,16,1)]),
    memory_case("indirect_byte_bank", "",
                "volatile unsigned char *p=(unsigned char*)0x02FFFFL; *p=65; "
                "*(volatile int*)VH_RESULT=(*p==65);", [(values.RES,16,1),(0x02FFFF,8,65)]),
    memory_case("indirect_word_bank", "",
                "volatile unsigned int *p=(unsigned int*)0x02FFFFL; *p=0x1234; "
                "*(volatile int*)VH_RESULT=(*p==0x1234);", [(values.RES,16,1),(0x02FFFF,16,0x1234)]),
    memory_case("indirect_long_bank", "",
                "volatile unsigned long *p=(unsigned long*)0x02FFFFL; *p=0x12345678L; "
                "*(volatile int*)VH_RESULT=(*p==0x12345678L);", [(values.RES,16,1),(0x02FFFF,32,0x12345678)]),
    memory_case("indirect_quad_bank", "",
                "volatile long long *p=(long long*)0x02FFFFL; *p=0x1122334455667788LL; "
                "*(volatile int*)VH_RESULT=(*p==0x1122334455667788LL);",
                [(values.RES,16,1),(0x02FFFF,32,0x55667788),(0x030003,32,0x11223344)]),
    memory_case("indirect_double_bank", "",
                "volatile double *p=(double*)0x02FFFFL; *p=3.25; "
                "*(volatile int*)VH_RESULT=(*p==3.25);",
                [(values.RES,16,1),(0x02FFFF,32,0),(0x030003,32,0x400A0000)]),
    memory_case("memcpy_size_t", "void *memcpy(void*,const void*,unsigned long);",
                "char src[4]={65,66,67,0}; char dst[4]; unsigned long n=4; "
                "char *p=memcpy(dst,src,n); volatile int *out=(int*)VH_RESULT; "
                "*out=(p==dst && dst[0]==65 && dst[2]==67);", [(values.RES,16,1)]),
    memory_case("memset_size_t", "void *memset(void*,int,unsigned long);",
                "char dst[4]; unsigned long n=4; char *p=memset(dst,65,n); "
                "volatile int *out=(int*)VH_RESULT; *out=(p==dst && dst[0]==65 && dst[3]==65);",
                [(values.RES,16,1)]),
    memory_case("memcpy_word_count", "void *memcpy(void*,const void*,unsigned int);",
                "char src[4]={65,66,67,0}; char dst[4]; "
                "char *p=memcpy(dst,src,4); volatile int *out=(int*)VH_RESULT; "
                "*out=(p==dst && dst[2]==67);", [(values.RES,16,1)]),
    memory_case("memset_long_character", "void *memset(void*,int,unsigned long);",
                "char dst[4]; long c=321L; char *p=memset(dst,c,4L); "
                "volatile int *out=(int*)VH_RESULT; *out=(p==dst && dst[3]==65);",
                [(values.RES,16,1)]),
    memory_case("memcpy_cross_bank", "void *memcpy(void*,const void*,unsigned long);",
                "*(volatile char*)0x02FFFFL=65; *(volatile char*)0x030000L=66; "
                "*(volatile char*)0x03FFFFL=67; "
                "char *p=memcpy((void*)0x05FFFFL,(const void*)0x02FFFFL,65537L); "
                "*(volatile int*)VH_RESULT=(p==(char*)0x05FFFFL);",
                [(values.RES,16,1), (0x05FFFF,8,65), (0x060000,8,66), (0x06FFFF,8,67)],
                # the three source bytes it plants, and the 65537-byte destination
                allow_writes=[(0x02FFFF, 0x030000), (0x03FFFF, 0x03FFFF), (0x05FFFF, 0x06FFFF)]),
    memory_case("memset_cross_bank", "void *memset(void*,int,unsigned long);",
                "*(volatile char*)0x070000L=77; "
                "char *p=memset((void*)0x05FFFFL,65,65537L); "
                "*(volatile int*)VH_RESULT=(p==(char*)0x05FFFFL);",
                [(values.RES,16,1), (0x05FFFF,8,65), (0x060000,8,65),
                 (0x06FFFF,8,65), (0x070000,8,77)],
                # the 65537-byte destination and the guard byte after it
                allow_writes=[(0x05FFFF, 0x070000)]),
    memory_case("memcpy_zero", "void *memcpy(void*,const void*,unsigned long);",
                "char a=65; char b=66; char *p=memcpy(&a,&b,0L); "
                "*(volatile int*)VH_RESULT=(p==&a && a==65);", [(values.RES,16,1)]),
    memory_case("memset_zero", "void *memset(void*,int,unsigned long);",
                "char a=65; char *p=memset(&a,66,0L); "
                "*(volatile int*)VH_RESULT=(p==&a && a==65);", [(values.RES,16,1)]),
]


if __name__ == "__main__":
    sys.exit(values.main())
