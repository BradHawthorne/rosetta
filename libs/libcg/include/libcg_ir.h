/**
 * @file libcg_ir.h
 * @brief P-code Intermediate Representation
 *
 * Stack-based p-code IR shared by all Rosetta language front-ends.
 * Inspired by ORCA's CGI (Code Generator Interface) design.
 *
 * The front-end calls cg_emit_*() functions to build a linear sequence
 * of p-code instructions. The code generator then optimizes and
 * translates these to 65816 assembly.
 */

#ifndef LIBCG_IR_H
#define LIBCG_IR_H

#include "libcg_types.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * P-code Opcodes
 *===========================================================================*/

/**
 * P-code instruction opcodes.
 *
 * Naming convention:
 *   PC_ = executable p-code
 *   DC_ = declarative p-code (data/structure definitions)
 *
 * Stack effect notation: (before -- after)
 *   PC_ADI: (a b -- a+b)
 *   PC_LDC: ( -- value)
 *   PC_STO: (addr value -- )
 */
typedef enum {
    /* === Data declarations === */
    DC_GLB,    /* Global variable: q=size                          */
    DC_LOC,    /* Local variable: q=offset, r=size                 */
    DC_LAB,    /* Label definition: q=label_id                     */
    DC_STR,    /* String constant: str=data                        */
    DC_CNS,    /* Named constant: q=value                          */
    DC_PIN,    /* Procedure/function entry info                    */
    DC_ENP,    /* End of procedure (triggers code generation)      */
    DC_SYM,    /* Debug symbol record                              */
    DC_PRM,    /* Parameter declaration: q=offset, r=size          */

    /* === Function entry/exit === */
    PC_ENT,    /* Function entry: q=local_size, r=param_size       */
    PC_RET,    /* Return from function: optype=return type         */
    PC_NAM,    /* Function name: str=name                          */
    PC_LNM,    /* Line number: q=line_number                       */

    /* === Loads (push value onto stack) === */
    PC_LDC,    /* Load constant: opnd/lval/rval by optype          */
               /*   ( -- value)                                    */
    PC_LDO,    /* Load global: q=displacement, str=name            */
               /*   ( -- value)                                    */
    PC_LOD,    /* Load local: q=offset                             */
               /*   ( -- value)                                    */
    PC_LAO,    /* Load address of global: str=name                 */
               /*   ( -- addr)                                     */
    PC_LLA,    /* Load address of local: q=offset                  */
               /*   ( -- addr)                                     */
    PC_LDA,    /* Load indirect with offset: q=offset              */
               /*   (addr -- value)                                */
    PC_IND,    /* Load indirect: q=offset                          */
               /*   (addr -- value)                                */
    PC_LCA,    /* Load string constant address: q=string_id        */
               /*   ( -- addr)                                     */
    PC_LOP,    /* Load parameter: q=param_offset                   */
               /*   ( -- value)                                    */
    PC_LAP,    /* Load address of parameter: q=param_offset        */
               /*   ( -- addr)                                     */

    /* === Stores (pop value from stack) === */
    PC_SRO,    /* Store global: str=name                           */
               /*   (value -- )                                    */
    PC_STR,    /* Store local: q=offset                            */
               /*   (value -- )                                    */
    PC_STO,    /* Store indirect                                   */
               /*   (addr value -- )                               */
    PC_COP,    /* Copy block: q=size                               */
               /*   (src_addr dst_addr -- )                        */
    PC_CPO,    /* Copy block, operand order reversed               */
               /*   (dst_addr src_addr -- )                        */

    /* === Word arithmetic (16-bit signed) === */
    PC_ADI,    /* Add integers       (a b -- a+b)                  */
    PC_SBI,    /* Subtract integers  (a b -- a-b)                  */
    PC_MPI,    /* Multiply integers  (a b -- a*b)                  */
    PC_DVI,    /* Divide integers    (a b -- a/b)                  */
    PC_MOD,    /* Modulus            (a b -- a%b)                  */
    PC_NGI,    /* Negate integer     (a -- -a)                     */
    PC_INC,    /* Increment          (a -- a+q)  q=amount          */
    PC_DEC,    /* Decrement          (a -- a-q)  q=amount          */
    PC_ABI,    /* Absolute value     (a -- |a|)                    */

    /* === Word arithmetic (16-bit unsigned) === */
    PC_UMI,    /* Unsigned multiply  (a b -- a*b)                  */
    PC_UDI,    /* Unsigned divide    (a b -- a/b)                  */
    PC_UIM,    /* Unsigned modulus   (a b -- a%b)                  */

    /* === Long arithmetic (32-bit signed) === */
    PC_ADL,    /* Add long           (a b -- a+b)                  */
    PC_SBL,    /* Subtract long      (a b -- a-b)                  */
    PC_MPL,    /* Multiply long      (a b -- a*b)                  */
    PC_DVL,    /* Divide long        (a b -- a/b)                  */
    PC_MDL,    /* Modulus long       (a b -- a%b)                  */
    PC_NGL,    /* Negate long        (a -- -a)                     */
    PC_ABL,    /* Absolute long      (a -- |a|)                    */

    /* === Long arithmetic (32-bit unsigned) === */
    PC_UML,    /* Unsigned multiply long  (a b -- a*b)             */
    PC_UDL,    /* Unsigned divide long    (a b -- a/b)             */
    PC_ULM,    /* Unsigned modulus long   (a b -- a%b)             */

    /* === Quad arithmetic (64-bit signed) === */
    PC_ADQ,    /* Add quad           (a b -- a+b)                  */
    PC_SBQ,    /* Subtract quad      (a b -- a-b)                  */
    PC_MPQ,    /* Multiply quad      (a b -- a*b)                  */
    PC_DVQ,    /* Divide quad        (a b -- a/b)                  */
    PC_MDQ,    /* Modulus quad       (a b -- a%b)                  */
    PC_NGQ,    /* Negate quad        (a -- -a)                     */

    /* === Quad arithmetic (64-bit unsigned) === */
    PC_UMQ,    /* Unsigned multiply quad  (a b -- a*b)             */
    PC_UDQ,    /* Unsigned divide quad    (a b -- a/b)             */
    PC_UQM,    /* Unsigned modulus quad   (a b -- a%b)             */

    /* === Quad bitwise (64-bit) === */
    PC_BNQ,    /* Bitwise AND quad   (a b -- a&b)                  */
    PC_BOQ,    /* Bitwise OR quad    (a b -- a|b)                  */
    PC_BXQ,    /* Bitwise XOR quad   (a b -- a^b)                  */
    PC_BTQ,    /* Bitwise NOT quad   (a -- ~a)                     */
    PC_SLQ,    /* Shift left quad    (a n -- a<<n)                 */
    PC_SRQ,    /* Shift right quad   (a n -- a>>n) unsigned        */
    PC_SAQ,    /* Arith shift right quad (a n -- a>>n) signed      */

    /* === Floating-point arithmetic === */
    PC_ADR,    /* Add real           (a b -- a+b)                  */
    PC_SBR,    /* Subtract real      (a b -- a-b)                  */
    PC_MPR,    /* Multiply real      (a b -- a*b)                  */
    PC_DVR,    /* Divide real        (a b -- a/b)                  */
    PC_NGR,    /* Negate real        (a -- -a)                     */
    PC_ABR,    /* Absolute real      (a -- |a|)                    */

    /* === Bitwise word (16-bit) === */
    PC_BAD,    /* Bitwise AND        (a b -- a&b)                  */
    PC_BIO,    /* Bitwise OR         (a b -- a|b)                  */
    PC_BXR,    /* Bitwise XOR        (a b -- a^b)                  */
    PC_BNT,    /* Bitwise NOT        (a -- ~a)                     */
    PC_SHL,    /* Shift left         (a n -- a<<n)                 */
    PC_SHR,    /* Shift right        (a n -- a>>n) unsigned        */
    PC_ASR,    /* Arith shift right  (a n -- a>>n) signed          */

    /* === Bitwise long (32-bit) === */
    PC_BNL,    /* Bitwise AND long   (a b -- a&b)                  */
    PC_BOL,    /* Bitwise OR long    (a b -- a|b)                  */
    PC_BXL,    /* Bitwise XOR long   (a b -- a^b)                  */
    PC_BTL,    /* Bitwise NOT long   (a -- ~a)                     */
    PC_SLL,    /* Shift left long    (a n -- a<<n)                 */
    PC_SLR,    /* Shift right long   (a n -- a>>n) unsigned        */
    PC_SAR,    /* Arith shift right long (a n -- a>>n) signed      */

    /* === Logical (short-circuit, result 0 or 1) === */
    PC_LND,    /* Logical AND        (a b -- a&&b)                 */
    PC_LOR,    /* Logical OR         (a b -- a||b)                 */
    PC_NOT,    /* Logical NOT        (a -- !a)                     */

    /* === Comparisons (result 0 or 1) === */
    PC_EQU,    /* Equal              (a b -- a==b)                 */
    PC_NEQ,    /* Not equal          (a b -- a!=b)                 */
    PC_GRT,    /* Greater than       (a b -- a>b)                  */
    PC_GEQ,    /* Greater or equal   (a b -- a>=b)                 */
    PC_LES,    /* Less than          (a b -- a<b)                  */
    PC_LEQ,    /* Less or equal      (a b -- a<=b)                 */

    /* === Type conversions === */
    PC_CNV,    /* Convert: q=from_type, r=to_type                  */
               /*   (value -- converted_value)                     */

    /* === Control flow === */
    PC_FJP,    /* Jump if false: q=label                           */
               /*   (cond -- )                                     */
    PC_TJP,    /* Jump if true: q=label                            */
               /*   (cond -- )                                     */
    PC_UJP,    /* Unconditional jump: q=label                      */
    PC_XJP,    /* Indexed jump (switch): q=min, r=max, s=default   */
               /*   (index -- )                                    */
    PC_CUP,    /* Call user procedure: str=name, q=arg_bytes       */
    PC_CUI,    /* Call indirect: q=arg_bytes                       */
               /*   (addr args... -- result)                       */
    PC_STK,    /* Stack cleanup: q=bytes_to_pop                    */

    /* === Memory operations === */
    PC_MOV,    /* Block move: q=size                               */
               /*   (src dst -- )                                  */
    PC_IXA,    /* Index array: q=element_size                      */
               /*   (base index -- addr)                           */

    /* === Stack manipulation === */
    PC_POP,    /* Discard top: q=bytes                             */
    PC_DUP,    /* Duplicate top                                    */
    PC_SWP,    /* Swap top two                                     */
    PC_PSH,    /* Push value to hardware stack for tool calls      */

    /* === Tool / system calls === */
    PC_TL1,    /* Tool call (no return): q=tool_number             */
    PC_TL2,    /* Tool call (with return): q=tool_number           */
    PC_TBOX,   /* C-CCITOOLBOX: a full sigdb-driven toolbox frame  */
               /*   q=callnum, r=ret_words, s=c_arg_bytes,         */
               /*   str=packed param kinds (1 char per param:      */
               /*   'w'=1 word, 'l'=2 words). Consumes the         */
               /*   caller's right-to-left C-pushed args (still on  */
               /*   the hw stack), re-pushes them in toolbox/Pascal */
               /*   order with result-space-first, LDX/JSL $E10000, */
               /*   pulls the result, cleans the C args, and leaves */
               /*   the C-ABI return value (A, or A:X for long).    */
    PC_GSOS,   /* C-GSOSCALL: a class-1 GS/OS inline dispatch.     */
               /*   q=class-1 selector (0x20NN), r=c_arg_bytes.    */
               /*   The caller pushed ONE C arg: a 4-byte pointer  */
               /*   to the param-block. Mirrors the asm _GSOSCALL  */
               /*   lowering (dir_rosetta.c): the runtime pointer  */
               /*   is patched into an inline `dc a4` slot, then    */
               /*   jsl $E100A8 ; dc i2'selector' ; dc a4'<blk>'.   */
               /*   Returns the GS/OS error word (carry->A).        */
    PC_ASM,    /* ORCA/C asm { ... }: str = the mini-assembler text,*/
               /*   one instruction per line.  Opaque to the         */
               /*   optimizer (like a call) and stack-neutral.       */
    PC_TRSV,   /* Reserve q result words on the stack (PHA each).  */
               /*   The toolbox/Pascal frame's first step: result  */
               /*   space goes in BEFORE the arguments.             */

    /* === Misc === */
    PC_NOP,    /* No operation                                     */
    PC_BNO,    /* Bounds check (optional): q=min, r=max            */
    PC_CSP,    /* Call standard procedure: q=procedure_id           */

    PC_PXA,    /* Pointer +/- 32-bit offset: q=scale (power of 2), */
               /*   r=1 to subtract.  (ptr off -- ptr')  Inline,    */
               /*   carrying into the bank (cf. PC_IXA: 16-bit,     */
               /*   low word only).                                 */

    PC_COUNT   /* Number of p-codes */
} pcode_t;

/*===========================================================================
 * Intermediate Code Record
 *===========================================================================*/

/**
 * A single p-code instruction in the IR stream.
 *
 * Linear linked list for sequential code; left/right children
 * are used after DAG construction for expression trees.
 */
typedef struct cg_ir_node {
    pcode_t opcode;             /* Operation */
    cg_type_t optype;           /* Operand/result type */
    int32_t q;                  /* Primary integer operand */
    int32_t r;                  /* Secondary integer operand */
    int32_t s;                  /* Tertiary integer operand */
    const char *str;            /* String operand (label name, etc.) */

    /* Type-specific operand values */
    union {
        int16_t word_val;       /* For CG_TYPE_WORD/UWORD */
        int32_t long_val;       /* For CG_TYPE_LONG/ULONG */
        int64_t quad_val;       /* For CG_TYPE_LLONG/ULLONG */
        double  real_val;       /* For CG_TYPE_REAL..EXTENDED */
        struct {                /* For DC_STR */
            const char *data;
            int length;
        } str_val;
    } operand;

    /* DAG tree pointers (built by dag.c) */
    struct cg_ir_node *left;
    struct cg_ir_node *right;
    int parents;                /* Reference count for CSE */

    /* Linked list */
    struct cg_ir_node *next;
    struct cg_ir_node *lowered_store; /* PC_LLA: the PC_STR its direct store became */

    /* Debug info */
    int line_number;
    const char *source_file;
} cg_ir_node_t;

/*===========================================================================
 * Builder Configuration
 *===========================================================================*/

/** Code generation options */
typedef struct {
    bool optimize;              /* Enable p-code optimization */
    bool native_peephole;       /* Enable 65816 peephole */
    bool debug_info;            /* Emit line number records */
    bool stack_check;           /* Emit stack overflow checks */
    bool range_check;           /* Emit bounds checking code */
    int  opt_level;             /* 0=none, 1=basic, 2=full */
    bool small_memory_model;    /* Use 16-bit pointers (bank 0 only) */
    bool tool_parms;            /* Generate tool-format parameters */
    bool pascal_strings;        /* Emit length-prefixed strings (Pascal) */
    const char *segment_name;   /* Output segment name */
    bool fixed_point;           /* Use 16.16 fixed-point instead of SANE float */
    /* Ledger CC-shape-gsos.  Code shape: false (default) = idealized, each
     * sequence chosen by bytes and cycles; true = the sequence MPW IIGS C /
     * Pascal emitted, to rebuild Apple's shipped files byte for byte.  The
     * ABI is the same in both. */
    bool mpw_shape;
    /* Ledger CG-acc-default.  Try the accumulator generator (gen_acc.c) on
     * each function first; the stack generator takes what it does not cover.
     * Off by default here (libcg's own tests and pciigs keep the stack
     * generator); cciigs turns it on unless --gen=stack. */
    bool acc_gen;
    /* Ledger CG-acc-pick.  With acc_gen, outside the MPW shape: generate a
     * function the accumulator generator covers both ways and keep the
     * smaller.  cciigs's default (--gen=best); off with --gen=acc. */
    bool acc_pick;
    int  inline_const_mul;      /* 0=speed (default), 1=size, 2=auto */
} cg_config_t;

/* Set from cg_config_t.inline_const_mul when a builder is created. */
extern int cg_inline_const_mul_mode;
int cg_const_inline_allowed(int inline_bytes, int call_bytes);
int cg_const_special32_allowed(void);

/** Default configuration.
 *
 * Ledger CG-02 acceptance (c): `opt_level` here was 1 while both shipped front
 * ends default to 0, so any consumer that took this struct without overriding
 * it silently got a different compiler from the one the tests exercise.  That
 * mattered a great deal while -O1/-O2 miscompiled universally, and it is still
 * a trap: a default should not disagree with what every caller in the tree
 * actually does.  Aligned to 0.  `native_peephole` stays on -- with CG-02 fixed
 * there are no hard-coded branch windows left for it to rewrite inside. */
#define CG_CONFIG_DEFAULT { \
    .optimize = true,           \
    .native_peephole = true,    \
    .debug_info = false,        \
    .stack_check = false,       \
    .range_check = false,       \
    .opt_level = 0,             \
    .small_memory_model = false,\
    .tool_parms = false,        \
    .pascal_strings = false,    \
    .segment_name = "CODE",     \
    .fixed_point = false,       \
    .mpw_shape = false,         \
    .acc_gen = false,           \
    .acc_pick = false,          \
    .inline_const_mul = 0       \
}

/*===========================================================================
 * Builder Handle (opaque)
 *===========================================================================*/

typedef struct cg_builder cg_builder_t;

/*===========================================================================
 * Builder Lifecycle
 *===========================================================================*/

/** Create a new code generator builder */
/* Ledger CC-07.  These four capacities are duplicated by `gen_builder_view_t`
 * in gen.c, a struct whose comment says its layout "must match ir.c exactly".
 * Two hand-kept copies of the same numbers is how they drift, so both sides
 * name these constants.
 *
 * CG_MAX_EXTERNS was 256.  cciigs emits one extern per prototype, and the
 * SHIPPED `iigs/tbox.h` declares 1275 of them -- so including it with
 * `iigs/records.h` overflowed by five times and libcg silently dropped over a
 * thousand extern declarations, every one of which the assembler would then
 * resolve to zero.  `cciigs_record_sizes` passed throughout. */
#define CG_MAX_STRINGS   1024
#define CG_MAX_GLOBALS   1024
#define CG_MAX_EXTERNS   4096
#define CG_MAX_FUNCTIONS 512

cg_builder_t *cg_builder_create(const cg_config_t *config);

/** True when the builder generates MPW IIGS C's code shape (config.mpw_shape). */
bool cg_builder_mpw_shape(const cg_builder_t *b);

/** True when the builder was configured for 16.16 fixed-point floats (-ffixed).
 *  A front end needs it to encode static float/double data in the model's
 *  storage format. */
bool cg_builder_fixed_point(const cg_builder_t *builder);

/** Free builder and all IR nodes */
void cg_builder_free(cg_builder_t *builder);

/** Ledger CC-07: NULL if every declaration fit, else the name of the first
 *  capacity that overflowed ("globals", "string literals", "functions",
 *  "externs", "runtime externs").  A front end that emits past a limit must
 *  refuse to write output -- the declaration was DROPPED, and the object would
 *  otherwise link and run with it missing. */
const char *cg_builder_overflow(const cg_builder_t *builder);

/** Reset builder for a new compilation unit */
void cg_builder_reset(cg_builder_t *builder);

/*===========================================================================
 * Global Declarations
 *===========================================================================*/

/** Declare an extern symbol (no storage, just EXTERN directive) */
void cg_decl_extern(cg_builder_t *b, const char *name);

/** Declare a global variable */
void cg_decl_global(cg_builder_t *b, const char *name, cg_type_t type, int size);

/** Declare a global variable with initial value */
void cg_decl_global_init(cg_builder_t *b, const char *name, cg_type_t type,
                          int size, int32_t value);

/** Declare a global array with initializer list */
void cg_decl_global_array_init(cg_builder_t *b, const char *name, cg_type_t elem_type,
                                int elem_size, const int32_t *values, int count);

/** Declare a global pointer initialized to a string constant */
void cg_decl_global_string_ref(cg_builder_t *b, const char *name, int string_id);

/** An address constant inside a global's initializer: `size` bytes at byte
 *  `offset` hold the address of `sym` plus `addend`, emitted as
 *  `DC I<size>'sym+addend'` so the linker relocates it (all 24 bits). */
typedef struct {
    int offset;
    int size;
    const char *sym;
    int32_t addend;
} cg_data_reloc_t;

/** Attach an address constant to the most recently declared global (GSnux R0
 *  (4): static pointer, function-pointer and string-table initializers). */
void cg_decl_global_reloc(cg_builder_t *b, int offset, int size,
                          const char *sym, int32_t addend);

/** Require the most recent global named `name` to start at a multiple of
 *  `align` (GSnux R0 (5)).  The data block is emitted after `ALIGN n` (n the
 *  largest alignment asked for), with `DS` padding before each aligned global. */
void cg_decl_global_align(cg_builder_t *b, const char *name, int align);

/** The global just declared as NAME is an array, struct or union: under the
 *  MPW shape it is laid out in `~arrays` (ledger CG-mpw-data). */
void cg_decl_global_aggregate(cg_builder_t *b, const char *name);

/** Declare a string constant, returns string ID */
int cg_decl_string(cg_builder_t *b, const char *data, int length);

/** Declare a named constant */
void cg_decl_const(cg_builder_t *b, const char *name, int32_t value);

/*===========================================================================
 * Function Boundaries
 *===========================================================================*/

/** Begin a function definition */
void cg_begin_function(cg_builder_t *b, const char *name,
                       int local_size, int param_size);

/** Export an additional entry symbol at the current function's first byte.
 *  Used by Pascal programs to retain their source-level program name while
 *  also satisfying the runtime's stable `main` entry contract. */
void cg_function_set_entry_alias(cg_builder_t *b, const char *alias);

/** Keep the function currently being built private to its object file: its PROC has no
 *  EXPORT, so the assembler writes a private GLOBAL that the linker resolves only within
 *  the same object.  For a routine the language scopes to its compilation unit (a Pascal
 *  routine nested in another or declared only in a unit's implementation; C `static`).
 *  Ledger PC-private. */
void cg_function_set_private(cg_builder_t *b);

/** Mark the function currently being built as __saveds (toolbox/GS-OS callback):
 *  the prologue saves the caller DP+DBR and establishes DBR=$00 + its own DP,
 *  and the epilogue restores both before the return.  Additive — call after
 *  cg_begin_function(); a non-__saveds function never calls this. */
void cg_function_set_saveds(cg_builder_t *b);

/** The function returns a long long (ledger CC-78), as ORCA/C 2.2 does it
 *  (Gen.pas GenCup/GenRetRev): the caller reserves eight bytes before the
 *  arguments and calls with X = their bank-0 address; the prologue saves X
 *  in the four-byte frame local at `slot` (bank byte zeroed), and the return
 *  stores the value through it.  The result is then on the caller's stack
 *  where its value belongs, once the arguments are gone.  `slot` must be a
 *  direct-page offset below 254.  Call after cg_begin_function(). */
void cg_function_set_quad_return(cg_builder_t *b, int slot);

/** The volatile objects a function accesses (ledger CG-05, TST-21).  The
 *  optimisers keep every load of these and may still drop, forward or
 *  replace any other load.  `all` is the fallback when the front end cannot
 *  name the object: then every load in the function is kept.  A set that
 *  overflows becomes `all`. */
#define CG_VOLATILE_MAX 16
typedef struct {
    bool all;
    int nglobals;
    const char *globals[CG_VOLATILE_MAX];      /* symbol names */
    int nlocals;                               /* PC_LOD/LLA offset ranges */
    int32_t local_off[CG_VOLATILE_MAX], local_size[CG_VOLATILE_MAX];
    int nparams;                               /* PC_LOP/LAP offset ranges */
    int32_t param_off[CG_VOLATILE_MAX], param_size[CG_VOLATILE_MAX];
    bool qualified;     /* an access through a volatile type, not only an asm
                           operand (ledger CG-acc-fixes) */
} cg_volatile_set_t;

/** Does the set name anything at all? */
bool cg_volatile_any(const cg_volatile_set_t *vs);
/** Is the local range [off, off+size) volatile in this set? */
bool cg_volatile_local(const cg_volatile_set_t *vs, int32_t off, int32_t size);
/** Is the global `name` volatile in this set? */
bool cg_volatile_global(const cg_volatile_set_t *vs, const char *name);

/** The function currently being built accesses a volatile object the front
 *  end cannot name: the optimisers keep every load in it (ledger CG-05). */
void cg_function_set_volatile(cg_builder_t *b);

/** The function currently being built accesses the named volatile object:
 *  a global (its symbol name), a local (PC_LOD offset range) or a parameter
 *  (PC_LOP offset range).  Loads of anything else stay optimisable. */
void cg_function_note_volatile_global(cg_builder_t *b, const char *name);
void cg_function_note_volatile_local(cg_builder_t *b, int32_t offset, int32_t size);
void cg_function_note_volatile_param(cg_builder_t *b, int32_t offset, int32_t size);

/** The function currently being built accesses an object through a volatile
 *  type (an asm operand alone is noted above without this).  The accumulator
 *  generator, which reuses A and merges loads, leaves such a function to the
 *  stack generator (ledger CG-acc-fixes). */
void cg_function_note_volatile_qualified(cg_builder_t *b);

/** The automatic objects the front end declared in a function, in
 *  declaration order (ledger CG-acc-2).  The accumulator generator lays them
 *  out as MPW IIGS C did; the stack generator ignores the list.  A list that
 *  overflows is marked, and the function is then left to the stack generator. */
#define CG_LOCAL_NOTE_MAX 64
typedef struct {
    bool overflow;
    int n;
    int32_t off[CG_LOCAL_NOTE_MAX], size[CG_LOCAL_NOTE_MAX];   /* PC_LOD/LLA ranges */
} cg_local_set_t;

/** The function currently being built declares an automatic object at the
 *  local offset range [offset, offset+size). */
void cg_function_note_local(cg_builder_t *b, int32_t offset, int32_t size);

/** End a function definition (triggers code generation for the function) */
void cg_end_function(cg_builder_t *b);

/** Resize the current function's frame (its PC_ENT and record) once the body
 *  is emitted and the locals it allocated are known. */
void cg_function_set_local_size(cg_builder_t *b, int local_size);

/*===========================================================================
 * P-code Emission: Loads
 *===========================================================================*/

/** Load a word constant */
void cg_emit_ldc_word(cg_builder_t *b, int16_t value);

/** Load a long constant */
void cg_emit_ldc_long(cg_builder_t *b, int32_t value);

/** Load a quad (64-bit) constant */
void cg_emit_ldc_quad(cg_builder_t *b, int64_t value);

/** Load a real constant */
void cg_emit_ldc_real(cg_builder_t *b, double value);

/** Load a local variable */
void cg_emit_load_local(cg_builder_t *b, int offset, cg_type_t type);

/** Load a function parameter (stack-relative) */
void cg_emit_load_param(cg_builder_t *b, int offset, cg_type_t type);

/** Load address of a function parameter */
void cg_emit_addr_param(cg_builder_t *b, int offset);

/** Load a global variable */
void cg_emit_load_global(cg_builder_t *b, const char *name, cg_type_t type);

/** Load a FAR global variable (in a possibly non-zero bank): emits forced-LONG
 *  addressing (LDAL, $AF), bank-independent.  Additive over the near variant. */
void cg_emit_load_global_far(cg_builder_t *b, const char *name, cg_type_t type);

/** Load address of a local variable */
void cg_emit_addr_local(cg_builder_t *b, int offset);

/** Load address of a global variable */
void cg_emit_addr_global(cg_builder_t *b, const char *name);

/** Load address of a FAR global variable: pushes the real load bank
 *  (`^label`) instead of an assumed bank 0. */
void cg_emit_addr_global_far(cg_builder_t *b, const char *name);

/** Load address of a string constant */
void cg_emit_load_string(cg_builder_t *b, int string_id);

/** Load indirect with offset */
void cg_emit_load_indirect(cg_builder_t *b, int offset, cg_type_t type);

/*===========================================================================
 * P-code Emission: Stores
 *===========================================================================*/

/** Store to a local variable */
void cg_emit_store_local(cg_builder_t *b, int offset, cg_type_t type);

/** Store to a global variable */
void cg_emit_store_global(cg_builder_t *b, const char *name, cg_type_t type);

/** Store to a FAR global variable (in a possibly non-zero bank): emits
 *  forced-LONG addressing (STAL, $8F), bank-independent. */
void cg_emit_store_global_far(cg_builder_t *b, const char *name, cg_type_t type);

/** Store indirect (address and value on stack) */
void cg_emit_store_indirect(cg_builder_t *b, cg_type_t type);

/** Block copy */
void cg_emit_copy_block(cg_builder_t *b, int size);

/*===========================================================================
 * P-code Emission: Arithmetic & Logic
 *===========================================================================*/

/** Emit a binary operation */
void cg_emit_binop(cg_builder_t *b, pcode_t op, cg_type_t type);

/** Emit a unary operation */
void cg_emit_unop(cg_builder_t *b, pcode_t op, cg_type_t type);

/** Emit increment/decrement */
void cg_emit_inc(cg_builder_t *b, int amount, cg_type_t type);
void cg_emit_dec(cg_builder_t *b, int amount, cg_type_t type);

/*===========================================================================
 * P-code Emission: Comparisons
 *===========================================================================*/

/** Emit a comparison (result is 0 or 1 on stack) */
void cg_emit_compare(cg_builder_t *b, pcode_t op, cg_type_t type);

/*===========================================================================
 * P-code Emission: Type Conversions
 *===========================================================================*/

/** Emit a type conversion */
void cg_emit_convert(cg_builder_t *b, cg_type_t from, cg_type_t to);

/*===========================================================================
 * P-code Emission: Control Flow
 *===========================================================================*/

/** Allocate a new label ID */
int cg_new_label(cg_builder_t *b);

/** Define a label at the current position */
void cg_emit_label(cg_builder_t *b, int label_id);

/** Branch if false (top of stack is 0) */
void cg_emit_fjp(cg_builder_t *b, int label_id);

/** Branch if true (top of stack is nonzero) */
void cg_emit_tjp(cg_builder_t *b, int label_id);

/** Unconditional jump */
void cg_emit_ujp(cg_builder_t *b, int label_id);

/** Indexed jump (switch dispatch) */
void cg_emit_xjp(cg_builder_t *b, int min_val, int max_val, int default_label);
/* Ledger CG-mpw-switch: the same, naming the switch's end label, where the MPW
 * shape's accumulator generator places the table and the dispatch. */
void cg_emit_xjp_end(cg_builder_t *b, int min_val, int max_val, int default_label,
                     int end_label);

/** Call a named function */
void cg_emit_call(cg_builder_t *b, const char *name,
                  int arg_bytes, cg_type_t return_type);

/** Call a runtime routine that uses the SANE "ABI => S" convention: the args
 *  are pushed by the caller, the CALLEE adjusts the stack, and the RESULT is
 *  left on the stack where the args were.  The caller emits the JSL and
 *  nothing else -- no cleanup, no result push.
 *
 *  Ledger RT-03.  `~Sqrt`, `~Sin`, `~Cos`, `~Exp`, `~Ln` and `~Arctan` return
 *  10 bytes in place; `~Round` pops 8 of its 10 and leaves 2.  Routed through
 *  plain cg_emit_call() they were treated as "result in A", which discarded a
 *  10-byte value entirely and left ~Round's stack 8 bytes high.  A 10-byte
 *  value has no register to return in, so the compiler is the side to change --
 *  which is what rt.s's own NOTE for each of these says. */
void cg_emit_call_stackret(cg_builder_t *b, const char *name,
                           int arg_bytes, cg_type_t return_type);

/** Call through function pointer */
void cg_emit_call_indirect(cg_builder_t *b,
                           int arg_bytes, cg_type_t return_type);

/** Call a named function with an explicit convention.
 *  pascal=false → C (caller pops args); pascal=true → Pascal/toolbox
 *  (CALLEE popped the args, so the caller does NOT clean up).  The
 *  caller must have pushed the args LEFT-TO-RIGHT for the pascal case. */
void cg_emit_call_conv(cg_builder_t *b, const char *name,
                       int arg_bytes, cg_type_t return_type, bool use_pascal);

/** Indirect call (through a function pointer) with an explicit convention.
 *  See cg_emit_call_conv for the pascal semantics. */
void cg_emit_call_indirect_conv(cg_builder_t *b,
                                int arg_bytes, cg_type_t return_type,
                                bool use_pascal);

/** Return from function */
void cg_emit_return(cg_builder_t *b, cg_type_t type);

/** Return from a function using an explicit convention.
 *  pascal=false → C (caller pops args, callee leaves them).
 *  pascal=true  → Pascal/toolbox: the CALLEE strips its own `param_bytes`
 *  of arguments off the stack on the way out (EndCall-style epilogue),
 *  preserving the return address. */
void cg_emit_return_conv(cg_builder_t *b, cg_type_t type,
                         bool use_pascal, int param_bytes);

/** Like cg_emit_return_conv, plus use_saveds: when true the epilogue restores
 *  the caller DP+DBR (PLD/PLB) saved by the __saveds prologue, before the RTL
 *  (and before any Pascal callee-pops arg strip). */
void cg_emit_return_conv_ex(cg_builder_t *b, cg_type_t type,
                            bool use_pascal, int param_bytes,
                            bool use_saveds);

/** Clean up stack after call */
void cg_emit_stack_cleanup(cg_builder_t *b, int bytes);

/*===========================================================================
 * P-code Emission: Memory & Arrays
 *===========================================================================*/

/** Index array: compute base + index * element_size (16-bit index, low word only) */
void cg_emit_index_array(cg_builder_t *b, int element_size);
/* The same for a base that is a named array (a bank-0 frame or one data
 * segment): the scaled index is added to the low word only (PC-21). */
void cg_emit_index_array_near(cg_builder_t *b, int element_size);

/** Pointer +/- a 32-bit offset, inline: (ptr off -- ptr').  The offset is scaled
 *  by `scale` (1 or a power of two, done with shifts) and added to, or with
 *  `subtract` taken from, the whole 32-bit pointer, carrying into the bank. */
void cg_emit_ptr_offset(cg_builder_t *b, int scale, bool subtract);

/** Block move */
void cg_emit_block_move(cg_builder_t *b, int size);

/*===========================================================================
 * P-code Emission: Stack & Misc
 *===========================================================================*/

/** Pop and discard bytes from stack */
void cg_emit_pop(cg_builder_t *b, int bytes);

/** Duplicate top of stack */
void cg_emit_dup(cg_builder_t *b, cg_type_t type);

/** Emit line number for debug info */
void cg_emit_line(cg_builder_t *b, int line_number);
/* -g only: tag subsequently emitted IR nodes. Filename remains borrowed until
 * cg_generate completes; no optimization nodes or barriers are inserted. */
void cg_set_source_location(cg_builder_t *b,const char *file,int line_number);

/** Emit a tool call */
void cg_emit_tool_call(cg_builder_t *b, int tool_number, bool has_return);

/** C-CCITOOLBOX: emit a full sigdb-driven toolbox-call frame.
 *
 * The caller has ALREADY pushed the call's arguments in C right-to-left order
 * (the existing AST_CALL arg-push loop), so the leftmost arg is on top of the
 * hardware stack.  This node lowers (in gen.c) to the byte-proven toolglue
 * frame: reserve result space, re-push the C args in toolbox/Pascal L->R order
 * by their ABI width, LDX #callnum / JSL $E10000, pull the result, clean the
 * C args, and leave the C-ABI return value (word in A, long/ptr in A:X).
 *
 *   callnum     the 0xFFTT toolbox call word (e.g. NewWindow = 0x090E)
 *   ret_words   sigdb_kind_words(ret): 0 (void), 1 (word/bool), 2 (long/ptr)
 *   ret_type    the C return cg_type (sizes the value left on the C stack)
 *   param_kind_words  one int per param: 1 (word) or 2 (long/ptr), in source
 *                     (left-to-right) order; needed to compute stack offsets
 *   nparams     number of params
 *   c_arg_bytes total bytes the caller pushed for the C args (for cleanup)
 */
void cg_emit_toolbox_call(cg_builder_t *b, int callnum, int ret_words,
                          cg_type_t ret_type, const int *param_kind_words,
                          int nparams, int c_arg_bytes);

/** C-GSOSCALL (Phase 4): emit a class-1 GS/OS inline dispatch.
 *
 * The caller has ALREADY pushed ONE C argument: a 4-byte pointer to the
 * GS/OS class-1 parameter block (the same param-block layout C-GSOSREC /
 * _GSOSREC builds on the asm side).  This node lowers (in gen.c) to the
 * byte-shape the asm _GSOSCALL desugar produces:
 *
 *     ; patch the runtime block pointer into the inline a4 slot
 *     PLA / STA _gsblkN     ; offset (low 16 bits)
 *     PLA / STA _gsblkN+2   ; bank byte
 *     jsl  $E100A8          ; class-1 dispatcher
 *     dc   i2'selector'     ; inline 0x20NN selector
 * _gsblkN dc a4'$000000'    ; inline param-block ptr (runtime-patched)
 *     ; GS/OS sets carry + A=error on failure; present A as the C word result
 *
 *   callnum      the class-1 selector (0x20NN, e.g. GetFileInfoGS = 0x2006)
 *   c_arg_bytes  bytes the caller pushed for the pointer arg (always 4)
 *   ret_type     the C return cg_type (a Word error code -> CG_TYPE_WORD)
 */
void cg_emit_gsos_call(cg_builder_t *b, int callnum, int c_arg_bytes,
                       cg_type_t ret_type);

/** Toolbox/Pascal frame, first step: reserve `words` result words on the
 *  stack (one PHA each) before the arguments are pushed. */
void cg_emit_result_space(cg_builder_t *b, int words);

/** ORCA/C `inline(code, addr)` call: the arguments were pushed left to right
 *  after cg_emit_result_space; this emits `LDX #code ; JSL addr`.  The
 *  callee pops the arguments and leaves the result in the reserved space,
 *  which is already the p-code value (a word, or a long with its low word on
 *  top), so nothing is pulled or re-pushed. */
void cg_emit_inline_call(cg_builder_t *b, int code, long addr,
                         int arg_bytes, cg_type_t return_type);

/** ORCA/C inline assembly: `text` is copied. */
void cg_emit_asm(cg_builder_t *b, const char *text);

/** No operation */
void cg_emit_nop(cg_builder_t *b);

/*===========================================================================
 * IR Inspection (for debugging/testing)
 *===========================================================================*/

/** Get the name of a p-code opcode */
const char *cg_pcode_name(pcode_t op);

/** Dump IR for a function to a file (human-readable) */
void cg_dump_ir(const cg_builder_t *b, FILE *out);

/* Ledger INT-06: the same IR as cg_dump_ir(), in ONE uniform machine-readable
 * node shape, so a golden IR can be diffed and a regression can assert on a
 * single key.  CG-01 and CG-02 are both lowering defects no oracle observed;
 * a golden IR localises that class of defect to a pass. */
void cg_dump_ir_json(const cg_builder_t *b, FILE *out);

/** Get the current IR node count */
int cg_ir_count(const cg_builder_t *b);

#ifdef __cplusplus
}
#endif

#endif /* LIBCG_IR_H */
