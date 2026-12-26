"""probes_def.py - one tiny C file per GNU C construct the GSnux census found in a gutted Linux kernel.

Copied from GSnux captures/gnuc-census-20261015/scripts/probes_def.py (the owner's own work). Each probe: key,
code, optional std (default c11), optional base (the same code without the construct; identical output for a
construct that should matter means parsed but ignored), optional expect_const (a value the probe should fold to),
optional effect (True when the construct should change the output). Attribute probes come from attribute_probes().
"""

P = []


def probe(key, code, **kw):
    P.append(dict(key=key, code=code.strip() + "\n", **kw))


# --- GNU expression and statement forms ---------------------------------------------------------------------------
probe("gnu:statement_expression", "int probe(int x) { return ({ int y = x + 1; y * 2; }); }",
      base="int probe(int x) { int y = x + 1; return y * 2; }")
probe("kw:typeof", "int x; typeof(x) y; int probe(void) { typeof(y) z = 3; return z; }")
probe("kw:typeof(c23)", "int x; typeof(x) y; int probe(void) { typeof(y) z = 3; return z; }", std="c23")
probe("kw:__typeof__", "int x; __typeof__(x) y; int probe(void) { __typeof__(y) z = 3; return z; }")
probe("kw:__typeof", "int x; __typeof(x) y; int probe(void) { __typeof(y) z = 3; return z; }")
probe("kw:__typeof_unqual__", "const int x = 1; int probe(void) { __typeof_unqual__(x) z = 3; z++; return z; }")
probe("kw:typeof_unqual(c23)", "const int x = 1; int probe(void) { typeof_unqual(x) z = 3; z++; return z; }",
      std="c23")
probe("kw:__auto_type", "int probe(int x) { __auto_type y = x + 1; return y; }")
probe("kw:_Generic", "int probe(void) { long v = 0; return _Generic(v, int: 1, long: 2, default: 3); }",
      expect_const=2)
probe("gnu:local_label", "int probe(int x) { { __label__ out; if (x) goto out; x = 2; out: ; } return x; }")
probe("gnu:label_address_&&", "int probe(int x) { void *p = &&l1; if (x) p = &&l2; goto *p; l1: return 1; l2: return 2; }")
probe("gnu:computed_goto", "int probe(void) { static void *t[] = { &&a, &&b }; goto *t[1]; a: return 1; b: return 2; }")
probe("gnu:elvis_?:", "int probe(int a, int b) { return a ?: b; }", base="int probe(int a, int b) { return a ? a : b; }")
probe("gnu:case_range", "int probe(int x) { switch (x) { case 1 ... 3: return 1; default: return 0; } }")
probe("gnu:designated_range_initializer", "int t[8] = { [0 ... 7] = 1 }; int probe(void) { return t[5]; }")
probe("gnu:binary_constant", "int probe(void) { return 0b101; }", expect_const=5)
probe("gnu:escape_\\e", "int probe(void) { return '\\e'; }", expect_const=27)
probe("gnu:__extension__", "__extension__ typedef long long ll; int probe(void) { return __extension__ 1; }")
probe("gnu:__const", "int f(__const int *p) { return *p; }", base="int f(const int *p) { return *p; }")
probe("gnu:__signed__", "typedef __signed__ char sc; int probe(void) { sc c = -1; return c; }")
probe("gnu:__alignof__", "int probe(void) { return __alignof__(long); }")
probe("gnu:__restrict", "void probe(int *__restrict a, int *__restrict b) { *a = *b; }",
      base="void probe(int *a, int *b) { *a = *b; }")
probe("gnu:enum_forward_declaration", "enum e; enum e { A, B }; int probe(void) { enum e v = B; return v; }")
probe("gnu:empty_struct_or_union", "struct e { }; int probe(void) { return sizeof(struct e); }", expect_const=0)
probe("gnu:zero_length_array", "struct s { int n; char d[0]; }; int probe(struct s *p) { return p->d[1]; }")
probe("gnu:zero_length_array(file scope)", "int z[0]; int probe(void) { return sizeof(z); }", expect_const=0)
probe("c23:empty_initializer_{}", "struct s { int a; long b; } v = {}; int probe(void) { struct s w = {}; return w.a + v.a; }")
probe("c23:empty_initializer_{}(c23)", "struct s { int a; long b; } v = {}; int probe(void) { struct s w = {}; return w.a + v.a; }",
      std="c23")
probe("gnu:file_scope_register_var", "register int r asm(\"x\"); int probe(void) { return r; }")
probe("ms:anonymous_tagged_member", "struct a { int x; }; struct b { struct a; int y; }; int probe(struct b *p) { return p->x + p->y; }")
probe("gnu:cast_to_union", "union u { int i; long l; }; union u probe(int x) { return (union u)x; }")
probe("gnu:void_pointer_arithmetic", "void *probe(void *p) { return p + 4; }",
      base="void *probe(void *p) { return (char *)p + 4; }")
probe("gnu:sizeof_void", "int probe(void) { return sizeof(void); }", expect_const=1)
probe("gnu:return_void_expression", "void g(void); void probe(void) { return g(); }")
probe("gnu:enumerator_beyond_int", "enum { BIG = 0x100000000ULL }; long long probe(void) { return BIG; }")
probe("gnu:enumerator_beyond_16bit_int", "enum { MID = 0x12345 }; long probe(void) { return MID; }", expect_const=0x2345)
probe("gnu:extra_semicolon_in_struct", "struct s { int a;; }; int probe(void) { return 0; }")
probe("gnu:extra_semicolon_file_scope", "int a; ; int probe(void) { return a; }")
probe("gnu:compound_literal_static_initializer", "struct s { int a; long b; }; static struct s v = (struct s){ 1, 2 }; "
      "int probe(void) { return v.a; }")
probe("gnu:flexible_struct_in_struct", "struct f { int n; int d[]; }; struct o { struct f a; int x; }; int probe(struct o *p) { return p->x; }")
probe("gnu:flexible_array_initializer", "struct s { int n; int d[]; }; static struct s v = { 2, { 1, 2 } }; "
      "int probe(void) { return v.d[1]; }")
probe("gnu:function_pointer_object_pointer", "int g(void); void *probe(void) { return (void *)g; }")
probe("gnu:cast_nonscalar_same_type", "struct s { long a, b; }; long probe(struct s v) { struct s w = (struct s)v; return w.a; }")
probe("gnu:nonconstant_case_label", "int probe(int x) { switch (x) { case (int)(2.5 * 2): return 1; } return 0; }")

# --- asm ----------------------------------------------------------------------------------------------------------
probe("asm:barrier(empty, memory clobber)", "void probe(void) { __asm__ __volatile__(\"\" : : : \"memory\"); }",
      base="void probe(void) { }")
probe("asm:empty(no clobber)", "void probe(void) { __asm__ __volatile__(\"\"); }", base="void probe(void) { }")
probe("asm:plain_template", "void probe(void) { __asm__ volatile(\"nop\"); }")
probe("asm:with_operands", "int probe(int x) { int r; __asm__(\"\" : \"=r\"(r) : \"0\"(x)); return r; }")
probe("asm:with_operands(m)", "int probe(int x) { __asm__ volatile(\"\" : \"+m\"(x)); return x; }")
probe("asm:goto", "int probe(void) { asm goto(\"\" : : : : lab); return 0; lab: return 1; }")
probe("asm:top_level", "__asm__(\"; top-level\"); int probe(void) { return 0; }")
probe("asm:label_or_register_var(file scope)", "int v __asm__(\"other_name\"); int probe(void) { return v; }")
probe("asm:label_or_register_var(local)", "int probe(void) { register int r __asm__(\"a\") = 1; return r; }")

# --- builtins -----------------------------------------------------------------------------------------------------
probe("builtin:__builtin_constant_p", "int probe(void) { return __builtin_constant_p(3); }", expect_const=1)
probe("builtin:__builtin_expect", "int probe(int x) { if (__builtin_expect(x, 0)) return 2; return 1; }")
probe("builtin:__builtin_types_compatible_p", "int probe(void) { return __builtin_types_compatible_p(int, int); }",
      expect_const=1)
probe("builtin:__builtin_choose_expr", "int probe(void) { return __builtin_choose_expr(1, 7, 9); }", expect_const=7)
probe("builtin:__builtin_offsetof", "struct s { long a; int b; }; int probe(void) { return __builtin_offsetof(struct s, b); }",
      expect_const=4)
probe("builtin:__builtin_prefetch", "void probe(int *p) { __builtin_prefetch(p); }")
probe("builtin:__builtin_clzll", "int probe(unsigned long long x) { return __builtin_clzll(x); }")
probe("builtin:__builtin_bswap32", "unsigned long probe(unsigned long x) { return __builtin_bswap32(x); }")
probe("builtin:__builtin_unreachable", "int probe(int x) { if (x) return 1; __builtin_unreachable(); }")
probe("builtin:__builtin_memcpy", "void probe(char *d, const char *s) { __builtin_memcpy(d, s, 4); }")
probe("builtin:__builtin_bswap16", "unsigned short probe(unsigned short x) { return __builtin_bswap16(x); }")
probe("builtin:__builtin_bswap64", "unsigned long long probe(unsigned long long x) { return __builtin_bswap64(x); }")
probe("builtin:__builtin_mul_overflow", "int probe(long a, long b, long *r) { return __builtin_mul_overflow(a, b, r); }")
probe("builtin:__builtin_object_size", "int probe(char *p) { return __builtin_object_size(p, 0); }")
probe("builtin:__builtin_add_overflow", "int probe(long a, long b, long *r) { return __builtin_add_overflow(a, b, r); }")
probe("builtin:__builtin_has_attribute", "void f(void) __attribute__((noreturn)); int probe(void) { return __builtin_has_attribute(f, noreturn); }")
probe("builtin:__builtin_sub_overflow", "int probe(long a, long b, long *r) { return __builtin_sub_overflow(a, b, r); }")
probe("builtin:__builtin_va_list", "typedef __builtin_va_list va_list; int probe(void) { return sizeof(va_list) > 0; }")
probe("builtin:__builtin_va_start", "int probe(int n, ...) { __builtin_va_list ap; int s; __builtin_va_start(ap, n); "
      "s = __builtin_va_arg(ap, int); __builtin_va_end(ap); return s; }")
probe("builtin:__builtin_va_end", "int probe(int n, ...) { __builtin_va_list ap; __builtin_va_start(ap, n); __builtin_va_end(ap); return n; }")
probe("builtin:__builtin_va_arg", "long probe(int n, ...) { __builtin_va_list ap; long s; __builtin_va_start(ap, n); "
      "s = __builtin_va_arg(ap, long); __builtin_va_end(ap); return s; }")
probe("builtin:__builtin_va_copy", "int probe(int n, ...) { __builtin_va_list a, b; __builtin_va_start(a, n); __builtin_va_copy(b, a); "
      "__builtin_va_end(b); __builtin_va_end(a); return n; }")
probe("builtin:__builtin_clzl", "int probe(unsigned long x) { return __builtin_clzl(x); }")
probe("builtin:__builtin_ctzl", "int probe(unsigned long x) { return __builtin_ctzl(x); }")
probe("builtin:__builtin_clz", "int probe(unsigned int x) { return __builtin_clz(x); }")
probe("builtin:__builtin_ctzll", "int probe(unsigned long long x) { return __builtin_ctzll(x); }")
probe("builtin:__builtin_ffs", "int probe(int x) { return __builtin_ffs(x); }")
probe("builtin:__builtin_return_address", "void *probe(void) { return __builtin_return_address(0); }")
probe("builtin:__builtin_frame_address", "void *probe(void) { return __builtin_frame_address(0); }")
probe("builtin:__builtin_extract_return_addr", "void *probe(void) { return __builtin_extract_return_addr(__builtin_return_address(0)); }")
probe("builtin:__builtin_strlen", "unsigned long probe(void) { return __builtin_strlen(\"abc\"); }", expect_const=3)
probe("builtin:__builtin_strcmp", "int probe(const char *a, const char *b) { return __builtin_strcmp(a, b); }")
probe("builtin:__builtin_isdigit", "int probe(int c) { return __builtin_isdigit(c); }")
probe("builtin:__builtin_counted_by_ref", "struct s { int n; int d[] __attribute__((counted_by(n))); }; "
      "int probe(struct s *p) { *__builtin_counted_by_ref(p->d) = 1; return p->n; }")

# --- ISO C the kernel leans on (C99, C11, C23) --------------------------------------------------------------------
probe("iso:long long", "void probe(unsigned long long *r, unsigned long long a, unsigned long long b) { *r = a * b + (a >> 3); }")
probe("iso:long long division", "void probe(unsigned long long *r, unsigned long long a, unsigned long b) { *r = a / b; }")
probe("iso:64-bit constants", "void probe(unsigned long long *r) { *r = 1ULL << 40; }")
probe("iso:64-bit parameter by value", "void probe(unsigned long long *r, unsigned long long a) { *r = a; }")
probe("iso:64-bit return by value", "unsigned long long probe(unsigned long long a) { return a + 1; }")
probe("iso:struct return by value (2 B)", "struct t2 { int a; }; struct t2 probe(int x) { struct t2 v = { x }; return v; }")
probe("iso:struct return by value (4 B)", "struct t4 { long a; }; struct t4 probe(long x) { struct t4 v = { x }; return v; }")
probe("iso:struct return by value (8 B)", "struct t8 { long a, b; }; struct t8 probe(long x) { struct t8 v = { x, x }; return v; }")
probe("iso:struct return by value (16 B)", "struct t16 { long a, b, c, d; }; struct t16 probe(long x) { struct t16 v = { x, x, x, x }; return v; }")
probe("iso:_Static_assert", "_Static_assert(sizeof(long) == 4, \"long\"); int probe(void) { _Static_assert(1, \"x\"); return 0; }")
probe("iso:anonymous_struct_union_member", "struct s { int k; union { int a; long b; }; struct { int c, d; }; }; "
      "int probe(struct s *p) { return p->a + p->c; }")
probe("iso:compound_literal", "struct p { int x, y; }; int probe(void) { return ((struct p){ 1, 2 }).y; }", expect_const=2)
probe("iso:flexible_array_member", "struct s { int n; int d[]; }; int probe(struct s *p) { return p->d[0]; }")
probe("iso:__func__", "const char *probe(void) { return __func__; }")
probe("iso:_Bool", "_Bool probe(int x) { return x; }")
probe("iso:inline", "static inline int g(int x) { return x + 1; } int probe(int x) { return g(x); }")
probe("iso:restrict", "void probe(int *restrict a, int *restrict b) { *a = *b; }")
probe("iso:designated_initializers", "struct s { int a, b; }; struct s v = { .b = 2 }; int t[4] = { [2] = 3 }; "
      "int probe(void) { return v.b + t[2]; }")
probe("iso:bit_fields (up to 16 bits)", "struct s { unsigned a : 3, b : 5, c : 16; }; int probe(struct s *p) { return p->b + p->c; }")
probe("iso:bit_fields (wider than 16 bits)", "struct s { unsigned a : 3; unsigned long c : 20; }; long probe(struct s *p) { return p->c; }")
probe("iso:mixed_declarations", "int probe(int n) { int s = 0; for (int i = 0; i < n; i++) s += i; int t = s; return t; }")

# --- pragmas ------------------------------------------------------------------------------------------------------
probe("pragma:GCC diagnostic", "#pragma GCC diagnostic push\n#pragma GCC diagnostic ignored \"-Wunused\"\n"
      "int probe(void) { return 0; }\n#pragma GCC diagnostic pop")
probe("pragma:pack(1)", "#pragma pack(1)\nstruct s { char a; long b; };\n#pragma pack()\nint probe(void) { return sizeof(struct s); }",
      expect_const=5)
probe("pragma:GCC unroll", "int probe(int *a) { int s = 0;\n#pragma GCC unroll 4\nfor (int i = 0; i < 8; i++) s += a[i]; return s; }")

# --- attributes: placement and arguments for each name the census found -------------------------------------------
FUNC_DECL = "void f(void) __attribute__((__{a}__{args}));\nvoid f(void) {{ }}\nint probe(void) {{ f(); return 0; }}"
FUNC_DEF_PRE = "__attribute__((__{a}__{args})) void f(void) {{ }}\nint probe(void) {{ f(); return 0; }}"
VAR = "int v __attribute__((__{a}__{args})) = 1;\nint probe(void) {{ return v; }}"
TYPE = "struct s {{ char a; long b; }} __attribute__((__{a}__{args}));\nint probe(void) {{ return sizeof(struct s); }}"
ATTR = {
    "section": ("var", '(".init.data")', True), "aligned": ("type", "(4)", True), "packed": ("type", "", True),
    "weak": ("func_def", "", True), "used": ("static_var", "", True), "unused": ("static_func", "", False),
    "noinline": ("inline_test", "", True), "always_inline": ("inline_test", "", True),
    "gnu_inline": ("gnu_inline", "", False), "no_instrument_function": ("func_def", "", False),
    "noreturn": ("noreturn", "", False), "error": ("func_decl", '("bad")', False),
    "warning": ("func_decl", '("odd")', False), "warn_unused_result": ("func_int", "", False),
    "format": ("format", "(printf, 1, 2)", False), "cold": ("func_def", "", False), "hot": ("func_def", "", False),
    "nonnull": ("ptr_func", "(1)", False), "const": ("func_int", "", False), "pure": ("func_int", "", False),
    "alloc_size": ("alloc", "(1)", False), "malloc": ("alloc", "", False), "designated_init": ("type", "", False),
    "cleanup": ("cleanup", "(release)", True), "assume_aligned": ("alloc", "(4)", False),
    "fallthrough": ("fallthrough", "", False), "counted_by": ("counted", "(n)", False),
    "transparent_union": ("tunion", "", False), "externally_visible": ("func_def", "", False),
    "alias": ("alias", '("target")', True), "nonstring": ("nonstring", "", False), "noclone": ("func_def", "", False),
    "no_sanitize_address": ("func_def", "", False), "no_profile_instrument_function": ("func_def", "", False),
    "visibility": ("func_def", '("hidden")', False), "no_stack_protector": ("func_def", "", False),
}
SHAPES = {
    "var": (VAR, "int v = 1;\nint probe(void) { return v; }"),
    "static_var": ("static int v __attribute__((__{a}__{args})) = 1;\nint probe(void) {{ return 0; }}",
                   "static int v = 1;\nint probe(void) { return 0; }"),
    "type": (TYPE, "struct s { char a; long b; };\nint probe(void) { return sizeof(struct s); }"),
    "func_def": (FUNC_DEF_PRE, "void f(void) { }\nint probe(void) { f(); return 0; }"),
    "func_decl": (FUNC_DECL.replace("void f(void) {{ }}\n", "").replace("f(); return 0;", "return 0;"),
                  "void f(void);\nint probe(void) { return 0; }"),
    "static_func": ("static void f(void) __attribute__((__{a}__{args}));\nstatic void f(void) {{ }}\nint probe(void) {{ return 0; }}",
                    "static void f(void);\nstatic void f(void) { }\nint probe(void) { return 0; }"),
    "inline_test": ("static int g(int x) __attribute__((__{a}__{args}));\nstatic int g(int x) {{ return x * 3; }}\n"
                    "int probe(int x) {{ return g(x) + 1; }}",
                    "static int g(int x) { return x * 3; }\nint probe(int x) { return g(x) + 1; }"),
    "gnu_inline": ("extern inline __attribute__((__{a}__{args})) int g(int x) {{ return x * 3; }}\n"
                   "int probe(int x) {{ return g(x) + 1; }}",
                   "static inline int g(int x) { return x * 3; }\nint probe(int x) { return g(x) + 1; }"),
    "noreturn": ("void die(void) __attribute__((__{a}__{args}));\nint probe(int x) {{ if (x) die(); return 1; }}",
                 "void die(void);\nint probe(int x) { if (x) die(); return 1; }"),
    "func_int": ("int g(int x) __attribute__((__{a}__{args}));\nint probe(int x) {{ return g(x); }}",
                 "int g(int x);\nint probe(int x) { return g(x); }"),
    "format": ("int pr(const char *f, ...) __attribute__((__{a}__{args}));\nint probe(void) {{ return pr(\"%d\", 1); }}",
               "int pr(const char *f, ...);\nint probe(void) { return pr(\"%d\", 1); }"),
    "ptr_func": ("int g(int *p) __attribute__((__{a}__{args}));\nint probe(int *p) {{ return g(p); }}",
                 "int g(int *p);\nint probe(int *p) { return g(p); }"),
    "alloc": ("void *m(unsigned long n) __attribute__((__{a}__{args}));\nvoid *probe(void) {{ return m(8); }}",
              "void *m(unsigned long n);\nvoid *probe(void) { return m(8); }"),
    "cleanup": ("void release(int *p);\nint probe(void) {{ int k __attribute__((__{a}__{args})) = 1; return k; }}",
                "void release(int *p);\nint probe(void) { int k = 1; return k; }"),
    "fallthrough": ("int probe(int x) {{ switch (x) {{ case 1: x++; __attribute__((__{a}__{args})); case 2: return x; }} return 0; }}",
                    "int probe(int x) { switch (x) { case 1: x++; case 2: return x; } return 0; }"),
    "counted": ("struct s {{ int n; int d[] __attribute__((__{a}__{args})); }};\nint probe(struct s *p) {{ return p->d[0]; }}",
                "struct s { int n; int d[]; };\nint probe(struct s *p) { return p->d[0]; }"),
    "tunion": ("typedef union {{ int *i; long *l; }} u_t __attribute__((__{a}__{args}));\nint g(u_t u);\n"
               "int probe(int *p) {{ return g(p); }}", None),
    "alias": ("int target(void) {{ return 1; }}\nint other(void) __attribute__((__{a}__{args}));\n"
              "int probe(void) {{ return other(); }}", None),
    "nonstring": ("char tag[4] __attribute__((__{a}__{args}));\nint probe(void) {{ return tag[0]; }}",
                  "char tag[4];\nint probe(void) { return tag[0]; }"),
}


def attribute_probes(names):
    out = []
    for a in names:
        shape, args, effect = ATTR.get(a, ("func_def", "", False))
        code, base = SHAPES[shape]
        out.append(dict(key="attr:" + a, code=code.format(a=a, args=args).strip() + "\n",
                        base=(base.strip() + "\n") if base else None, effect=effect,
                        expect_const=(4 if a == "aligned" else None)))
    # the spellings: plain names and the single-underscore keyword
    out.append(dict(key="attr:(plain spelling, before declaration)",
                    code="__attribute__((noinline)) int g(int x) { return x; }\nint probe(int x) { return g(x); }\n"))
    out.append(dict(key="attr:(__attribute keyword)",
                    code="int g(int x) __attribute((noinline));\nint g(int x) { return x; }\nint probe(int x) { return g(x); }\n"))
    return out


def all_probes(attr_names):
    return P + attribute_probes(attr_names)
