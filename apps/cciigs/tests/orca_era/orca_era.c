/* An ORCA/C-era unit (the owner's guardrail: GNU additions must not change it).
 * It uses as ordinary names what GNU mode reserves -- asm, __const, __inline,
 * __signed__, __typeof, __restrict, __volatile__, __alignof__, __extension__,
 * __COUNTER__, __INCLUDE_LEVEL__, __has_attribute -- and ORCA forms: pascal,
 * extended, comp, #pragma, #append-free includes, packed toolbox-style records,
 * enumerators in 0x8000..0xFFFF, adjacent globals of mixed size. */
#pragma keep "orca_era"
#pragma optimize 0
#pragma lint -1
#pragma noroot

#define __has_attribute(x) 0
#if __has_attribute(packed)
#error "the default mode must not know __has_attribute"
#endif

typedef struct Rect { int v1, h1, v2, h2; } Rect;
typedef struct EventRecord { int what; long message; long when; long where; int modifiers; } EventRecord;
enum ToolFlags { tfNone = 0, tfHigh = 0x4000, tfTop = 0x8000, tfAll = 0xFFFF };

int asm = 1;
int __const = 2;
int __inline = 3;
char __signed__ = 4;
long __typeof = 5L;
int __restrict = 6;
int __volatile__ = 7;
int __alignof__ = 8;
int __extension__ = 9;
int __COUNTER__ = 10;
int __INCLUDE_LEVEL__ = 11;
char gc = 'x';
long gl = 70000L;
Rect gr = { 1, 2, 3, 4 };
EventRecord gev;
enum ToolFlags gflags = tfTop;
extended gx;
comp gcomp;
int sizes[4] = { sizeof(Rect), sizeof(EventRecord), sizeof(enum ToolFlags), sizeof(gev) };

pascal int PasCall(int a, long b) { return a + (int) b; }

int sum(void) {
    return asm + __const + __inline + __signed__ + (int) __typeof + __restrict
         + __volatile__ + __alignof__ + __extension__ + __COUNTER__ + __INCLUDE_LEVEL__;
}

int main(void) {
    Rect r;
    r.v1 = gr.h2;
    gflags = (gflags & tfTop) ? tfAll : tfNone;
    return PasCall(sum(), gl) + r.v1 + sizes[0];
}
