/* sigdb_gen.h -- GENERATED.  DO NOT EDIT. */
/*
 * WHAT THIS IS, stated precisely, because the previous banner said something
 * else and a reader would have relied on it.
 *
 * These are INTERFACE FACTS, distilled to atomic primitives: a toolbox call's
 * name and number, its dispatcher address, and a record field's type, name,
 * byte offset and width.  Nothing else -- 4481 table rows, a handful of comment
 * lines, and not one line of third-party prose, macro body or code.  A call
 * number IS 0x0101 and a field IS at offset 6; there is exactly one correct
 * value for each, so matching the vendor here is convergence on the only right
 * answer, not derivation of its expression.  The names must match for the
 * obvious reason: source written against the real interface has to assemble.
 *
 * The previous banner read "Source: vendored Apple/ByteWorks ORCACDefs/<name>.h
 * (frozen copy)".  That described redistribution of vendor headers, which this
 * file is not and never was, and it contradicted CHANGELOG 3.0.0's "owned
 * interface layer (re-authored ORCA/toolbox facts)".  Ledger DOC-14.
 *
 * One table did carry vendor text and is gone: `FILE`, ORCA's private C-stdio
 * struct, whose rows held raw declaration fragments ("unsigned char *_ptr,
 * *_base,") in the TYPE column because the extractor never split a
 * multi-declarator line.  It was also unusable and wrong -- `_ptr` and `_base`
 * were lost entirely, `next` and `_end` both claimed offset 0, three of five
 * widths were 0 (which `_GSOSREC` rejects outright), and every name carried a
 * leading `*` so no lookup could match it.  A C library's internals are not a
 * GS/OS record type; nothing in the tree or the 194-module corpus referenced it.
 *
 * The invariant is machine-checked by the `sigdb_no_vendor_text` gate: no TYPE
 * column may contain declaration text.
 */
/*
 * Regenerated 2026-12-16 (ledger ROS-2) with tools/gen_sigdb.py from the ORCA/C
 * ORCACDefs headers (rosetta v1 apps/asmiigs/data/orcacdefs and the GS-24
 * MPW-IIGS ORCA_C copy give identical output), then curated as before: this
 * banner, no FILE struct (DOC-14), and FSTSpecific/FSTSpecificGS $2033 added
 * by hand.  The previous tables split 'char *name' as type 'char', name
 * '*name', width 1 or 0, so every later field of such a record sat at the
 * wrong offset, and SIG_NSTRUCTS said 146 for 145 rows.  The generator now
 * also sizes records embedded by value (GSString255, EnvelopeRec, GrafPort =
 * portSize $AA) and gsos.h's 'Longint' (DirEntryRecGS eof): no field is 0
 * wide.
 */
#ifndef SIGDB_GEN_H
#define SIGDB_GEN_H

/* ABI kinds for return/param values on the toolbox/Pascal stack. */
typedef enum { SIG_VOID, SIG_W2, SIG_L4, SIG_PTR4, SIG_BOOL2, SIG_REC4 } sig_kind_t;

typedef struct {
    const char *name;
    unsigned short callnum;   /* 0xFFTT */
    unsigned char  toolset;   /* callnum & 0xFF */
    unsigned char  func;      /* callnum >> 8   */
    sig_kind_t     ret;
    unsigned char  nparams;
    const sig_kind_t *params;
} sig_tool_t;

typedef struct {
    const char *name;
    unsigned short callnum;   /* 0x20NN class-1 */
    unsigned long  dispatcher;/* 0xE100A8 */
} sig_gsos_t;

typedef struct {
    const char *type;
    const char *name;
    unsigned short offset;
    unsigned short width;
} sig_field_t;

typedef struct {
    const char *name;
    unsigned short size;
    unsigned char  nfields;
    const sig_field_t *fields;
} sig_struct_t;

typedef struct {
    const char *name;
    long value;
} sig_const_t;

/* ===== SECTION: TOOLBOX CALLS (1275) ===== */
static const sig_kind_t sig_tp_6[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_7[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_8[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_9[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_10[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_11[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_12[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_13[] = { SIG_W2 };
static const sig_kind_t sig_tp_14[] = { SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_15[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_17[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_18[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_20[] = { SIG_BOOL2, SIG_PTR4 };
static const sig_kind_t sig_tp_21[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_22[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_23[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_24[] = { SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_25[] = { SIG_W2, SIG_W2, SIG_L4, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_28[] = { SIG_W2 };
static const sig_kind_t sig_tp_32[] = { SIG_L4, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_33[] = { SIG_L4, SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_34[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_35[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_36[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_37[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_38[] = { SIG_W2 };
static const sig_kind_t sig_tp_39[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_40[] = { SIG_W2 };
static const sig_kind_t sig_tp_41[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_42[] = { SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_43[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_47[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_49[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_50[] = { SIG_W2 };
static const sig_kind_t sig_tp_51[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_52[] = { SIG_W2 };
static const sig_kind_t sig_tp_53[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_54[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_55[] = { SIG_PTR4, SIG_PTR4, SIG_L4 };
static const sig_kind_t sig_tp_56[] = { SIG_PTR4, SIG_PTR4, SIG_L4 };
static const sig_kind_t sig_tp_57[] = { SIG_PTR4, SIG_PTR4, SIG_L4 };
static const sig_kind_t sig_tp_58[] = { SIG_PTR4, SIG_PTR4, SIG_L4 };
static const sig_kind_t sig_tp_60[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_67[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_68[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_69[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_70[] = { SIG_W2 };
static const sig_kind_t sig_tp_71[] = { SIG_REC4 };
static const sig_kind_t sig_tp_72[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_73[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_74[] = { SIG_W2 };
static const sig_kind_t sig_tp_75[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_76[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_78[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_79[] = { SIG_W2 };
static const sig_kind_t sig_tp_80[] = { SIG_W2 };
static const sig_kind_t sig_tp_81[] = { SIG_W2 };
static const sig_kind_t sig_tp_84[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_85[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_87[] = { SIG_W2 };
static const sig_kind_t sig_tp_88[] = { SIG_W2 };
static const sig_kind_t sig_tp_89[] = { SIG_W2 };
static const sig_kind_t sig_tp_90[] = { SIG_W2 };
static const sig_kind_t sig_tp_92[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_93[] = { SIG_PTR4, SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_94[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_W2, SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_96[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_98[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_99[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_100[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_101[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_104[] = { SIG_W2, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_105[] = { SIG_W2 };
static const sig_kind_t sig_tp_106[] = { SIG_W2, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_107[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_108[] = { SIG_W2, SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_109[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_111[] = { SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_112[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_114[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_119[] = { SIG_W2 };
static const sig_kind_t sig_tp_123[] = { SIG_REC4 };
static const sig_kind_t sig_tp_124[] = { SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_125[] = { SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_126[] = { SIG_W2, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_127[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_128[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_129[] = { SIG_W2 };
static const sig_kind_t sig_tp_130[] = { SIG_W2 };
static const sig_kind_t sig_tp_131[] = { SIG_W2 };
static const sig_kind_t sig_tp_132[] = { SIG_W2 };
static const sig_kind_t sig_tp_134[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_135[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_136[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_137[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_139[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_140[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_141[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_142[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_143[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_144[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_145[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_146[] = { SIG_REC4 };
static const sig_kind_t sig_tp_147[] = { SIG_REC4 };
static const sig_kind_t sig_tp_148[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_151[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_152[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_153[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_154[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_155[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_156[] = { SIG_W2 };
static const sig_kind_t sig_tp_158[] = { SIG_REC4 };
static const sig_kind_t sig_tp_159[] = { SIG_REC4 };
static const sig_kind_t sig_tp_160[] = { SIG_REC4 };
static const sig_kind_t sig_tp_161[] = { SIG_REC4 };
static const sig_kind_t sig_tp_162[] = { SIG_REC4 };
static const sig_kind_t sig_tp_163[] = { SIG_REC4 };
static const sig_kind_t sig_tp_165[] = { SIG_W2 };
static const sig_kind_t sig_tp_166[] = { SIG_W2 };
static const sig_kind_t sig_tp_167[] = { SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_168[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_169[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_170[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_171[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_172[] = { SIG_REC4 };
static const sig_kind_t sig_tp_174[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_176[] = { SIG_REC4 };
static const sig_kind_t sig_tp_178[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_180[] = { SIG_REC4 };
static const sig_kind_t sig_tp_182[] = { SIG_REC4 };
static const sig_kind_t sig_tp_184[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_185[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_186[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_187[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_188[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_189[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_190[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_191[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_192[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_193[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_194[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_195[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_196[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_197[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_198[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_199[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_200[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_201[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_202[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_203[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_204[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_205[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_206[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_207[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_208[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_209[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_210[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_211[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_212[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_214[] = { SIG_REC4 };
static const sig_kind_t sig_tp_215[] = { SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_216[] = { SIG_REC4 };
static const sig_kind_t sig_tp_217[] = { SIG_REC4, SIG_W2, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_218[] = { SIG_REC4, SIG_PTR4 };
static const sig_kind_t sig_tp_220[] = { SIG_REC4 };
static const sig_kind_t sig_tp_221[] = { SIG_REC4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_222[] = { SIG_REC4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_223[] = { SIG_REC4, SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_224[] = { SIG_REC4, SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_225[] = { SIG_REC4, SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_226[] = { SIG_REC4, SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_227[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_228[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_229[] = { SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_230[] = { SIG_REC4 };
static const sig_kind_t sig_tp_231[] = { SIG_REC4 };
static const sig_kind_t sig_tp_232[] = { SIG_REC4 };
static const sig_kind_t sig_tp_233[] = { SIG_REC4 };
static const sig_kind_t sig_tp_234[] = { SIG_REC4 };
static const sig_kind_t sig_tp_235[] = { SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_236[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_237[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_238[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_239[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_240[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_241[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_242[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_243[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_245[] = { SIG_REC4 };
static const sig_kind_t sig_tp_246[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_247[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_248[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_249[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_250[] = { SIG_REC4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_251[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_252[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_257[] = { SIG_REC4 };
static const sig_kind_t sig_tp_259[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_260[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_261[] = { SIG_W2 };
static const sig_kind_t sig_tp_263[] = { SIG_REC4 };
static const sig_kind_t sig_tp_265[] = { SIG_W2 };
static const sig_kind_t sig_tp_267[] = { SIG_L4 };
static const sig_kind_t sig_tp_269[] = { SIG_W2 };
static const sig_kind_t sig_tp_271[] = { SIG_W2 };
static const sig_kind_t sig_tp_273[] = { SIG_W2 };
static const sig_kind_t sig_tp_274[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_275[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_276[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_277[] = { SIG_W2 };
static const sig_kind_t sig_tp_278[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_279[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_280[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_281[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_282[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_283[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_284[] = { SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_285[] = { SIG_W2 };
static const sig_kind_t sig_tp_287[] = { SIG_REC4 };
static const sig_kind_t sig_tp_289[] = { SIG_REC4 };
static const sig_kind_t sig_tp_290[] = { SIG_REC4 };
static const sig_kind_t sig_tp_291[] = { SIG_W2 };
static const sig_kind_t sig_tp_292[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_293[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_295[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_296[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_297[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_298[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_299[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_300[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_301[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_304[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_305[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_306[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_307[] = { SIG_REC4 };
static const sig_kind_t sig_tp_309[] = { SIG_REC4 };
static const sig_kind_t sig_tp_312[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_313[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_314[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_315[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_317[] = { SIG_REC4 };
static const sig_kind_t sig_tp_319[] = { SIG_W2 };
static const sig_kind_t sig_tp_321[] = { SIG_L4 };
static const sig_kind_t sig_tp_323[] = { SIG_PTR4, SIG_PTR4, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_324[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_325[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_326[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_327[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_329[] = { SIG_W2 };
static const sig_kind_t sig_tp_340[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_341[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_343[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_345[] = { SIG_W2 };
static const sig_kind_t sig_tp_346[] = { SIG_W2 };
static const sig_kind_t sig_tp_347[] = { SIG_PTR4, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_348[] = { SIG_W2 };
static const sig_kind_t sig_tp_350[] = { SIG_W2, SIG_L4, SIG_L4, SIG_REC4, SIG_W2 };
static const sig_kind_t sig_tp_352[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_353[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_355[] = { SIG_W2 };
static const sig_kind_t sig_tp_356[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_357[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_358[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_359[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_360[] = { SIG_W2, SIG_L4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_361[] = { SIG_W2, SIG_L4, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_362[] = { SIG_W2 };
static const sig_kind_t sig_tp_364[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_370[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_371[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_372[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_373[] = { SIG_W2 };
static const sig_kind_t sig_tp_374[] = { SIG_W2 };
static const sig_kind_t sig_tp_375[] = { SIG_W2 };
static const sig_kind_t sig_tp_380[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_381[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_382[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_383[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_384[] = { SIG_W2 };
static const sig_kind_t sig_tp_385[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_386[] = { SIG_W2 };
static const sig_kind_t sig_tp_388[] = { SIG_W2 };
static const sig_kind_t sig_tp_395[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_398[] = { SIG_W2 };
static const sig_kind_t sig_tp_403[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_404[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_406[] = { SIG_W2 };
static const sig_kind_t sig_tp_407[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_408[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_409[] = { SIG_W2 };
static const sig_kind_t sig_tp_411[] = { SIG_W2 };
static const sig_kind_t sig_tp_412[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_413[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_414[] = { SIG_W2 };
static const sig_kind_t sig_tp_415[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_416[] = { SIG_W2 };
static const sig_kind_t sig_tp_417[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_418[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_425[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_426[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_427[] = { SIG_PTR4, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_428[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_429[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_433[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_434[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_435[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_436[] = { SIG_W2 };
static const sig_kind_t sig_tp_453[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_454[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_455[] = { SIG_L4, SIG_L4 };
static const sig_kind_t sig_tp_456[] = { SIG_L4, SIG_L4 };
static const sig_kind_t sig_tp_457[] = { SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_458[] = { SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_459[] = { SIG_L4 };
static const sig_kind_t sig_tp_460[] = { SIG_L4 };
static const sig_kind_t sig_tp_461[] = { SIG_L4 };
static const sig_kind_t sig_tp_462[] = { SIG_L4 };
static const sig_kind_t sig_tp_463[] = { SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_464[] = { SIG_L4 };
static const sig_kind_t sig_tp_465[] = { SIG_L4 };
static const sig_kind_t sig_tp_466[] = { SIG_REC4 };
static const sig_kind_t sig_tp_467[] = { SIG_L4 };
static const sig_kind_t sig_tp_468[] = { SIG_L4 };
static const sig_kind_t sig_tp_469[] = { SIG_L4 };
static const sig_kind_t sig_tp_470[] = { SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_471[] = { SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_472[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_473[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_474[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_475[] = { SIG_L4, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_476[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_477[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_478[] = { SIG_W2, SIG_PTR4, SIG_W2, SIG_BOOL2 };
static const sig_kind_t sig_tp_479[] = { SIG_REC4, SIG_PTR4, SIG_W2, SIG_BOOL2 };
static const sig_kind_t sig_tp_480[] = { SIG_PTR4, SIG_W2, SIG_BOOL2 };
static const sig_kind_t sig_tp_481[] = { SIG_PTR4, SIG_W2, SIG_BOOL2 };
static const sig_kind_t sig_tp_482[] = { SIG_W2 };
static const sig_kind_t sig_tp_489[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_490[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_491[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_495[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_496[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_497[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_498[] = { SIG_W2 };
static const sig_kind_t sig_tp_499[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_500[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_501[] = { SIG_W2 };
static const sig_kind_t sig_tp_502[] = { SIG_W2 };
static const sig_kind_t sig_tp_503[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_504[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_505[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_506[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_507[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_508[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_509[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_510[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_511[] = { SIG_W2 };
static const sig_kind_t sig_tp_512[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_513[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_515[] = { SIG_W2 };
static const sig_kind_t sig_tp_520[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_521[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_522[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_523[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_524[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_525[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_526[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_527[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_528[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_529[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_530[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_531[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_533[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_534[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_535[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_536[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_537[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_538[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_539[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_540[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_541[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_542[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_544[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_545[] = { SIG_BOOL2, SIG_PTR4 };
static const sig_kind_t sig_tp_546[] = { SIG_BOOL2, SIG_PTR4 };
static const sig_kind_t sig_tp_547[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_549[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_550[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_551[] = { SIG_REC4, SIG_PTR4 };
static const sig_kind_t sig_tp_552[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_553[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_554[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_555[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_556[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_557[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_558[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_559[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_560[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_561[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_562[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_563[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_564[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_565[] = { SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_566[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_567[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_568[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_569[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_570[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_571[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_572[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_573[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_574[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_575[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_576[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_577[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_578[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_579[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_580[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_581[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_582[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_583[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_584[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_585[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_586[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_587[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_588[] = { SIG_REC4 };
static const sig_kind_t sig_tp_589[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_590[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_593[] = { SIG_PTR4, SIG_REC4, SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_594[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_595[] = { SIG_W2 };
static const sig_kind_t sig_tp_597[] = { SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_598[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_600[] = { SIG_BOOL2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_601[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_602[] = { SIG_W2, SIG_PTR4, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_603[] = { SIG_PTR4, SIG_L4, SIG_PTR4, SIG_PTR4, SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_604[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_605[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_606[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_608[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_609[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_612[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_613[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_614[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_615[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_617[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_622[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_624[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_626[] = { SIG_REC4, SIG_W2 };
static const sig_kind_t sig_tp_627[] = { SIG_W2 };
static const sig_kind_t sig_tp_628[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_629[] = { SIG_W2 };
static const sig_kind_t sig_tp_631[] = { SIG_REC4 };
static const sig_kind_t sig_tp_633[] = { SIG_W2 };
static const sig_kind_t sig_tp_634[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_635[] = { SIG_W2 };
static const sig_kind_t sig_tp_636[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_638[] = { SIG_W2 };
static const sig_kind_t sig_tp_641[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_642[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_643[] = { SIG_W2 };
static const sig_kind_t sig_tp_644[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_645[] = { SIG_W2 };
static const sig_kind_t sig_tp_646[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_647[] = { SIG_W2 };
static const sig_kind_t sig_tp_648[] = { SIG_W2 };
static const sig_kind_t sig_tp_649[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_650[] = { SIG_W2 };
static const sig_kind_t sig_tp_651[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_652[] = { SIG_W2 };
static const sig_kind_t sig_tp_653[] = { SIG_W2 };
static const sig_kind_t sig_tp_656[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_657[] = { SIG_BOOL2, SIG_W2 };
static const sig_kind_t sig_tp_658[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_659[] = { SIG_REC4 };
static const sig_kind_t sig_tp_661[] = { SIG_W2 };
static const sig_kind_t sig_tp_662[] = { SIG_W2 };
static const sig_kind_t sig_tp_663[] = { SIG_BOOL2, SIG_W2 };
static const sig_kind_t sig_tp_664[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_665[] = { SIG_W2 };
static const sig_kind_t sig_tp_666[] = { SIG_REC4, SIG_W2 };
static const sig_kind_t sig_tp_667[] = { SIG_W2 };
static const sig_kind_t sig_tp_668[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_669[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_670[] = { SIG_REC4 };
static const sig_kind_t sig_tp_671[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_673[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_674[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_675[] = { SIG_W2, SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_676[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_677[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_678[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_679[] = { SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_682[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_683[] = { SIG_W2 };
static const sig_kind_t sig_tp_684[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_685[] = { SIG_W2 };
static const sig_kind_t sig_tp_686[] = { SIG_W2 };
static const sig_kind_t sig_tp_687[] = { SIG_W2 };
static const sig_kind_t sig_tp_688[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_690[] = { SIG_W2, SIG_PTR4, SIG_W2, SIG_W2, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_692[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_697[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_W2, SIG_W2, SIG_W2, SIG_W2, SIG_PTR4, SIG_REC4, SIG_PTR4 };
static const sig_kind_t sig_tp_698[] = { SIG_REC4 };
static const sig_kind_t sig_tp_699[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_700[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_701[] = { SIG_REC4 };
static const sig_kind_t sig_tp_702[] = { SIG_REC4 };
static const sig_kind_t sig_tp_703[] = { SIG_REC4 };
static const sig_kind_t sig_tp_704[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_705[] = { SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_707[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_708[] = { SIG_W2, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_709[] = { SIG_W2, SIG_W2, SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_710[] = { SIG_W2, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_711[] = { SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_712[] = { SIG_REC4 };
static const sig_kind_t sig_tp_713[] = { SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_714[] = { SIG_REC4 };
static const sig_kind_t sig_tp_715[] = { SIG_W2, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_716[] = { SIG_REC4 };
static const sig_kind_t sig_tp_717[] = { SIG_PTR4, SIG_REC4, SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_720[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_721[] = { SIG_REC4 };
static const sig_kind_t sig_tp_722[] = { SIG_REC4, SIG_REC4 };
static const sig_kind_t sig_tp_723[] = { SIG_REC4 };
static const sig_kind_t sig_tp_724[] = { SIG_REC4 };
static const sig_kind_t sig_tp_725[] = { SIG_REC4 };
static const sig_kind_t sig_tp_728[] = { SIG_REC4 };
static const sig_kind_t sig_tp_729[] = { SIG_BOOL2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_730[] = { SIG_REC4 };
static const sig_kind_t sig_tp_731[] = { SIG_L4, SIG_REC4 };
static const sig_kind_t sig_tp_732[] = { SIG_REC4, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_733[] = { SIG_W2, SIG_W2, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_734[] = { SIG_W2, SIG_W2, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_735[] = { SIG_REC4 };
static const sig_kind_t sig_tp_736[] = { SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_737[] = { SIG_PTR4, SIG_L4 };
static const sig_kind_t sig_tp_738[] = { SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_739[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_740[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_741[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_743[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_744[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_745[] = { SIG_PTR4, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_746[] = { SIG_PTR4, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_747[] = { SIG_W2, SIG_PTR4, SIG_L4 };
static const sig_kind_t sig_tp_748[] = { SIG_PTR4, SIG_L4 };
static const sig_kind_t sig_tp_749[] = { SIG_PTR4, SIG_L4 };
static const sig_kind_t sig_tp_750[] = { SIG_W2, SIG_PTR4, SIG_L4 };
static const sig_kind_t sig_tp_757[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_758[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_759[] = { SIG_W2, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_760[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_761[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_762[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_763[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_764[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_765[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_772[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_774[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_775[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_776[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_W2, SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_777[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_778[] = { SIG_W2, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_779[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_781[] = { SIG_L4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_782[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_783[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_784[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_786[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_791[] = { SIG_REC4 };
static const sig_kind_t sig_tp_792[] = { SIG_REC4 };
static const sig_kind_t sig_tp_793[] = { SIG_REC4 };
static const sig_kind_t sig_tp_794[] = { SIG_REC4 };
static const sig_kind_t sig_tp_795[] = { SIG_PTR4, SIG_PTR4, SIG_BOOL2 };
static const sig_kind_t sig_tp_796[] = { SIG_REC4, SIG_PTR4 };
static const sig_kind_t sig_tp_797[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_798[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_799[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_800[] = { SIG_REC4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_802[] = { SIG_W2 };
static const sig_kind_t sig_tp_813[] = { SIG_W2 };
static const sig_kind_t sig_tp_814[] = { SIG_W2 };
static const sig_kind_t sig_tp_816[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_817[] = { SIG_REC4 };
static const sig_kind_t sig_tp_819[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_824[] = { SIG_PTR4, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_825[] = { SIG_REC4 };
static const sig_kind_t sig_tp_826[] = { SIG_PTR4, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_827[] = { SIG_REC4 };
static const sig_kind_t sig_tp_828[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_829[] = { SIG_W2, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_830[] = { SIG_REC4 };
static const sig_kind_t sig_tp_831[] = { SIG_REC4 };
static const sig_kind_t sig_tp_832[] = { SIG_W2, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_833[] = { SIG_REC4 };
static const sig_kind_t sig_tp_834[] = { SIG_REC4 };
static const sig_kind_t sig_tp_835[] = { SIG_REC4 };
static const sig_kind_t sig_tp_836[] = { SIG_REC4 };
static const sig_kind_t sig_tp_837[] = { SIG_PTR4, SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_838[] = { SIG_REC4 };
static const sig_kind_t sig_tp_839[] = { SIG_PTR4, SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_844[] = { SIG_W2 };
static const sig_kind_t sig_tp_845[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_846[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_847[] = { SIG_PTR4, SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_848[] = { SIG_W2, SIG_REC4 };
static const sig_kind_t sig_tp_849[] = { SIG_REC4 };
static const sig_kind_t sig_tp_850[] = { SIG_REC4 };
static const sig_kind_t sig_tp_852[] = { SIG_REC4 };
static const sig_kind_t sig_tp_854[] = { SIG_W2 };
static const sig_kind_t sig_tp_859[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_860[] = { SIG_PTR4, SIG_BOOL2, SIG_L4 };
static const sig_kind_t sig_tp_861[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_W2, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_862[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_863[] = { SIG_PTR4, SIG_W2, SIG_PTR4, SIG_W2, SIG_PTR4, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_864[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_865[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_866[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_867[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_868[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_869[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_870[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_871[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_872[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_873[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_874[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_875[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_876[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_877[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_878[] = { SIG_REC4 };
static const sig_kind_t sig_tp_879[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_880[] = { SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_881[] = { SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_882[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_883[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_884[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_885[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_886[] = { SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_887[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_888[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_889[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_890[] = { SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_891[] = { SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_892[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_893[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_894[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_895[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_896[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_897[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_898[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_901[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_902[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_903[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_904[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_905[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_915[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_916[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_917[] = { SIG_W2 };
static const sig_kind_t sig_tp_918[] = { SIG_W2 };
static const sig_kind_t sig_tp_920[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_923[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_924[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_926[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_931[] = { SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_932[] = { SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_933[] = { SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_934[] = { SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_935[] = { SIG_BOOL2 };
static const sig_kind_t sig_tp_936[] = { SIG_W2, SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_937[] = { SIG_W2, SIG_W2, SIG_W2, SIG_PTR4, SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_938[] = { SIG_W2, SIG_W2, SIG_PTR4, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_939[] = { SIG_W2, SIG_W2, SIG_PTR4, SIG_W2, SIG_PTR4, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_940[] = { SIG_W2 };
static const sig_kind_t sig_tp_941[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_942[] = { SIG_W2, SIG_W2, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_943[] = { SIG_W2, SIG_W2, SIG_PTR4, SIG_W2, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_945[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_950[] = { SIG_W2 };
static const sig_kind_t sig_tp_951[] = { SIG_W2 };
static const sig_kind_t sig_tp_952[] = { SIG_W2, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_953[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_955[] = { SIG_W2 };
static const sig_kind_t sig_tp_956[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_958[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_963[] = { SIG_W2 };
static const sig_kind_t sig_tp_967[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_968[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_970[] = { SIG_BOOL2 };
static const sig_kind_t sig_tp_971[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_974[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_976[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_981[] = { SIG_W2 };
static const sig_kind_t sig_tp_982[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_983[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_984[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_985[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_986[] = { SIG_REC4, SIG_W2 };
static const sig_kind_t sig_tp_987[] = { SIG_REC4, SIG_W2 };
static const sig_kind_t sig_tp_988[] = { SIG_REC4, SIG_W2 };
static const sig_kind_t sig_tp_989[] = { SIG_REC4, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_990[] = { SIG_REC4, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_992[] = { SIG_REC4, SIG_W2 };
static const sig_kind_t sig_tp_993[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_994[] = { SIG_REC4, SIG_W2 };
static const sig_kind_t sig_tp_995[] = { SIG_W2 };
static const sig_kind_t sig_tp_996[] = { SIG_REC4 };
static const sig_kind_t sig_tp_999[] = { SIG_W2 };
static const sig_kind_t sig_tp_1000[] = { SIG_REC4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1007[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1008[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1009[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1010[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1011[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1013[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1014[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1015[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1016[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1017[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1018[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1019[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1020[] = { SIG_PTR4, SIG_W2, SIG_PTR4, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1021[] = { SIG_W2, SIG_PTR4, SIG_REC4 };
static const sig_kind_t sig_tp_1022[] = { SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1024[] = { SIG_W2 };
static const sig_kind_t sig_tp_1029[] = { SIG_W2 };
static const sig_kind_t sig_tp_1030[] = { SIG_PTR4, SIG_L4, SIG_PTR4, SIG_L4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1031[] = { SIG_PTR4, SIG_L4, SIG_PTR4, SIG_L4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1034[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1035[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1037[] = { SIG_W2 };
static const sig_kind_t sig_tp_1042[] = { SIG_L4, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1043[] = { SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1044[] = { SIG_W2 };
static const sig_kind_t sig_tp_1045[] = { SIG_PTR4, SIG_W2, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1046[] = { SIG_W2 };
static const sig_kind_t sig_tp_1047[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1048[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1049[] = { SIG_W2, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1050[] = { SIG_W2 };
static const sig_kind_t sig_tp_1052[] = { SIG_W2 };
static const sig_kind_t sig_tp_1054[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1055[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1056[] = { SIG_W2, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1057[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1058[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1059[] = { SIG_L4, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1060[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1061[] = { SIG_W2, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1062[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1063[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1064[] = { SIG_W2 };
static const sig_kind_t sig_tp_1066[] = { SIG_W2 };
static const sig_kind_t sig_tp_1067[] = { SIG_W2 };
static const sig_kind_t sig_tp_1068[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1069[] = { SIG_W2 };
static const sig_kind_t sig_tp_1070[] = { SIG_W2 };
static const sig_kind_t sig_tp_1071[] = { SIG_W2 };
static const sig_kind_t sig_tp_1072[] = { SIG_PTR4, SIG_L4, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1073[] = { SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1074[] = { SIG_W2, SIG_PTR4, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1075[] = { SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1076[] = { SIG_W2, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_1077[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1078[] = { SIG_W2, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_1079[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1080[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1082[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1087[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1088[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1089[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1090[] = { SIG_W2 };
static const sig_kind_t sig_tp_1091[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_1092[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1099[] = { SIG_W2 };
static const sig_kind_t sig_tp_1100[] = { SIG_W2 };
static const sig_kind_t sig_tp_1102[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1103[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1104[] = { SIG_W2 };
static const sig_kind_t sig_tp_1105[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1109[] = { SIG_W2 };
static const sig_kind_t sig_tp_1111[] = { SIG_W2 };
static const sig_kind_t sig_tp_1113[] = { SIG_W2 };
static const sig_kind_t sig_tp_1115[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1116[] = { SIG_W2 };
static const sig_kind_t sig_tp_1117[] = { SIG_W2 };
static const sig_kind_t sig_tp_1118[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1119[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1120[] = { SIG_W2 };
static const sig_kind_t sig_tp_1122[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1127[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1128[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1129[] = { SIG_W2, SIG_PTR4, SIG_L4, SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1130[] = { SIG_W2, SIG_PTR4, SIG_L4, SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1131[] = { SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1132[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1133[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1134[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1135[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1136[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1137[] = { SIG_PTR4, SIG_L4, SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1138[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1139[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1140[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1141[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1142[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1143[] = { SIG_W2, SIG_PTR4, SIG_L4, SIG_W2, SIG_PTR4, SIG_L4 };
static const sig_kind_t sig_tp_1144[] = { SIG_W2, SIG_PTR4, SIG_L4, SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1145[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1146[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1147[] = { SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1148[] = { SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1149[] = { SIG_L4, SIG_PTR4, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1150[] = { SIG_L4, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_1152[] = { SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1153[] = { SIG_W2, SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1154[] = { SIG_W2, SIG_L4, SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_1156[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1157[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1164[] = { SIG_W2 };
static const sig_kind_t sig_tp_1165[] = { SIG_W2 };
static const sig_kind_t sig_tp_1166[] = { SIG_W2 };
static const sig_kind_t sig_tp_1167[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1168[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1170[] = { SIG_W2 };
static const sig_kind_t sig_tp_1171[] = { SIG_W2, SIG_BOOL2 };
static const sig_kind_t sig_tp_1172[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1173[] = { SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_1174[] = { SIG_W2 };
static const sig_kind_t sig_tp_1175[] = { SIG_BOOL2, SIG_BOOL2 };
static const sig_kind_t sig_tp_1176[] = { SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_1177[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1178[] = { SIG_W2 };
static const sig_kind_t sig_tp_1179[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1180[] = { SIG_PTR4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1181[] = { SIG_W2 };
static const sig_kind_t sig_tp_1182[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1183[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1184[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1185[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1186[] = { SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1187[] = { SIG_W2, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1190[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1191[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1192[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1193[] = { SIG_W2, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1196[] = { SIG_W2 };
static const sig_kind_t sig_tp_1201[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1202[] = { SIG_W2 };
static const sig_kind_t sig_tp_1203[] = { SIG_W2 };
static const sig_kind_t sig_tp_1204[] = { SIG_L4 };
static const sig_kind_t sig_tp_1205[] = { SIG_L4 };
static const sig_kind_t sig_tp_1206[] = { SIG_L4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1207[] = { SIG_L4, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1208[] = { SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_1209[] = { SIG_L4, SIG_L4 };
static const sig_kind_t sig_tp_1210[] = { SIG_L4, SIG_PTR4 };
static const sig_kind_t sig_tp_1211[] = { SIG_L4, SIG_L4 };
static const sig_kind_t sig_tp_1212[] = { SIG_W2, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_1213[] = { SIG_W2 };
static const sig_kind_t sig_tp_1214[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1215[] = { SIG_W2 };
static const sig_kind_t sig_tp_1216[] = { SIG_W2 };
static const sig_kind_t sig_tp_1217[] = { SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1218[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1219[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1220[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1221[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1222[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1223[] = { SIG_W2, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1224[] = { SIG_W2, SIG_L4, SIG_W2 };
static const sig_kind_t sig_tp_1225[] = { SIG_W2, SIG_W2, SIG_L4 };
static const sig_kind_t sig_tp_1226[] = { SIG_W2 };
static const sig_kind_t sig_tp_1227[] = { SIG_W2 };
static const sig_kind_t sig_tp_1228[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1229[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1230[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1231[] = { SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1232[] = { SIG_W2 };
static const sig_kind_t sig_tp_1233[] = { SIG_W2 };
static const sig_kind_t sig_tp_1234[] = { SIG_W2 };
static const sig_kind_t sig_tp_1235[] = { SIG_W2 };
static const sig_kind_t sig_tp_1236[] = { SIG_W2, SIG_PTR4, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1237[] = { SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1238[] = { SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1244[] = { SIG_W2, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1250[] = { SIG_W2, SIG_W2, SIG_W2, SIG_PTR4 };
static const sig_kind_t sig_tp_1251[] = { SIG_W2 };
static const sig_kind_t sig_tp_1256[] = { SIG_PTR4, SIG_PTR4, SIG_W2 };
static const sig_kind_t sig_tp_1257[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1258[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1259[] = { SIG_PTR4, SIG_PTR4 };
static const sig_kind_t sig_tp_1260[] = { SIG_REC4, SIG_REC4, SIG_W2, SIG_W2, SIG_W2 };
static const sig_kind_t sig_tp_1261[] = { SIG_W2 };
static const sig_kind_t sig_tp_1262[] = { SIG_PTR4 };
static const sig_kind_t sig_tp_1263[] = { SIG_W2 };

static const sig_tool_t sig_tools[] = {
    { "TLBootInit", 0x0101, 0x01, 0x01, SIG_VOID, 0, 0 },
    { "TLStartUp", 0x0201, 0x01, 0x02, SIG_VOID, 0, 0 },
    { "TLShutDown", 0x0301, 0x01, 0x03, SIG_VOID, 0, 0 },
    { "TLVersion", 0x0401, 0x01, 0x04, SIG_W2, 0, 0 },
    { "TLReset", 0x0501, 0x01, 0x05, SIG_VOID, 0, 0 },
    { "TLStatus", 0x0601, 0x01, 0x06, SIG_BOOL2, 0, 0 },
    { "GetTSPtr", 0x0901, 0x01, 0x09, SIG_PTR4, 2, sig_tp_6 },
    { "SetTSPtr", 0x0A01, 0x01, 0x0A, SIG_VOID, 3, sig_tp_7 },
    { "GetFuncPtr", 0x0B01, 0x01, 0x0B, SIG_PTR4, 2, sig_tp_8 },
    { "GetWAP", 0x0C01, 0x01, 0x0C, SIG_PTR4, 2, sig_tp_9 },
    { "SetWAP", 0x0D01, 0x01, 0x0D, SIG_VOID, 3, sig_tp_10 },
    { "LoadTools", 0x0E01, 0x01, 0x0E, SIG_VOID, 1, sig_tp_11 },
    { "LoadOneTool", 0x0F01, 0x01, 0x0F, SIG_VOID, 2, sig_tp_12 },
    { "UnloadOneTool", 0x1001, 0x01, 0x10, SIG_VOID, 1, sig_tp_13 },
    { "TLMountVolume", 0x1101, 0x01, 0x11, SIG_W2, 6, sig_tp_14 },
    { "TLTextMountVolume", 0x1201, 0x01, 0x12, SIG_W2, 4, sig_tp_15 },
    { "SaveTextState", 0x1301, 0x01, 0x13, SIG_PTR4, 0, 0 },
    { "RestoreTextState", 0x1401, 0x01, 0x14, SIG_VOID, 1, sig_tp_17 },
    { "MessageCenter", 0x1501, 0x01, 0x15, SIG_VOID, 3, sig_tp_18 },
    { "SetDefaultTPT", 0x1601, 0x01, 0x16, SIG_VOID, 0, 0 },
    { "MessageByName", 0x1701, 0x01, 0x17, SIG_REC4, 2, sig_tp_20 },
    { "StartUpTools", 0x1801, 0x01, 0x18, SIG_PTR4, 3, sig_tp_21 },
    { "ShutDownTools", 0x1901, 0x01, 0x19, SIG_VOID, 2, sig_tp_22 },
    { "GetMsgHandle", 0x1A01, 0x01, 0x1A, SIG_PTR4, 2, sig_tp_23 },
    { "AcceptRequests", 0x1B01, 0x01, 0x1B, SIG_VOID, 3, sig_tp_24 },
    { "SendRequest", 0x1C01, 0x01, 0x1C, SIG_VOID, 5, sig_tp_25 },
    { "MMBootInit", 0x0102, 0x02, 0x01, SIG_VOID, 0, 0 },
    { "MMStartUp", 0x0202, 0x02, 0x02, SIG_W2, 0, 0 },
    { "MMShutDown", 0x0302, 0x02, 0x03, SIG_VOID, 1, sig_tp_28 },
    { "MMVersion", 0x0402, 0x02, 0x04, SIG_W2, 0, 0 },
    { "MMReset", 0x0502, 0x02, 0x05, SIG_VOID, 0, 0 },
    { "MMStatus", 0x0602, 0x02, 0x06, SIG_BOOL2, 0, 0 },
    { "NewHandle", 0x0902, 0x02, 0x09, SIG_PTR4, 4, sig_tp_32 },
    { "ReAllocHandle", 0x0A02, 0x02, 0x0A, SIG_VOID, 5, sig_tp_33 },
    { "RestoreHandle", 0x0B02, 0x02, 0x0B, SIG_VOID, 1, sig_tp_34 },
    { "AddToOOMQueue", 0x0C02, 0x02, 0x0C, SIG_VOID, 1, sig_tp_35 },
    { "RemoveFromOOMQueue", 0x0D02, 0x02, 0x0D, SIG_VOID, 1, sig_tp_36 },
    { "DisposeHandle", 0x1002, 0x02, 0x10, SIG_VOID, 1, sig_tp_37 },
    { "DisposeAll", 0x1102, 0x02, 0x11, SIG_VOID, 1, sig_tp_38 },
    { "PurgeHandle", 0x1202, 0x02, 0x12, SIG_VOID, 1, sig_tp_39 },
    { "PurgeAll", 0x1302, 0x02, 0x13, SIG_VOID, 1, sig_tp_40 },
    { "GetHandleSize", 0x1802, 0x02, 0x18, SIG_L4, 1, sig_tp_41 },
    { "SetHandleSize", 0x1902, 0x02, 0x19, SIG_VOID, 2, sig_tp_42 },
    { "FindHandle", 0x1A02, 0x02, 0x1A, SIG_PTR4, 1, sig_tp_43 },
    { "FreeMem", 0x1B02, 0x02, 0x1B, SIG_L4, 0, 0 },
    { "MaxBlock", 0x1C02, 0x02, 0x1C, SIG_L4, 0, 0 },
    { "TotalMem", 0x1D02, 0x02, 0x1D, SIG_L4, 0, 0 },
    { "CheckHandle", 0x1E02, 0x02, 0x1E, SIG_VOID, 1, sig_tp_47 },
    { "CompactMem", 0x1F02, 0x02, 0x1F, SIG_VOID, 0, 0 },
    { "HLock", 0x2002, 0x02, 0x20, SIG_VOID, 1, sig_tp_49 },
    { "HLockAll", 0x2102, 0x02, 0x21, SIG_VOID, 1, sig_tp_50 },
    { "HUnlock", 0x2202, 0x02, 0x22, SIG_VOID, 1, sig_tp_51 },
    { "HUnlockAll", 0x2302, 0x02, 0x23, SIG_VOID, 1, sig_tp_52 },
    { "SetPurge", 0x2402, 0x02, 0x24, SIG_VOID, 2, sig_tp_53 },
    { "SetPurgeAll", 0x2502, 0x02, 0x25, SIG_VOID, 2, sig_tp_54 },
    { "PtrToHand", 0x2802, 0x02, 0x28, SIG_VOID, 3, sig_tp_55 },
    { "HandToPtr", 0x2902, 0x02, 0x29, SIG_VOID, 3, sig_tp_56 },
    { "HandToHand", 0x2A02, 0x02, 0x2A, SIG_VOID, 3, sig_tp_57 },
    { "BlockMove", 0x2B02, 0x02, 0x2B, SIG_VOID, 3, sig_tp_58 },
    { "RealFreeMem", 0x2F02, 0x02, 0x2F, SIG_L4, 0, 0 },
    { "SetHandleID", 0x3002, 0x02, 0x30, SIG_W2, 2, sig_tp_60 },
    { "MTBootInit", 0x0103, 0x03, 0x01, SIG_VOID, 0, 0 },
    { "MTStartUp", 0x0203, 0x03, 0x02, SIG_VOID, 0, 0 },
    { "MTShutDown", 0x0303, 0x03, 0x03, SIG_VOID, 0, 0 },
    { "MTVersion", 0x0403, 0x03, 0x04, SIG_W2, 0, 0 },
    { "MTReset", 0x0503, 0x03, 0x05, SIG_VOID, 0, 0 },
    { "MTStatus", 0x0603, 0x03, 0x06, SIG_BOOL2, 0, 0 },
    { "WriteBRam", 0x0903, 0x03, 0x09, SIG_VOID, 1, sig_tp_67 },
    { "ReadBRam", 0x0A03, 0x03, 0x0A, SIG_VOID, 1, sig_tp_68 },
    { "WriteBParam", 0x0B03, 0x03, 0x0B, SIG_VOID, 2, sig_tp_69 },
    { "ReadBParam", 0x0C03, 0x03, 0x0C, SIG_W2, 1, sig_tp_70 },
    { "WriteTimeHex", 0x0E03, 0x03, 0x0E, SIG_VOID, 1, sig_tp_71 },
    { "ReadAsciiTime", 0x0F03, 0x03, 0x0F, SIG_VOID, 1, sig_tp_72 },
    { "SetVector", 0x1003, 0x03, 0x10, SIG_VOID, 2, sig_tp_73 },
    { "GetVector", 0x1103, 0x03, 0x11, SIG_PTR4, 1, sig_tp_74 },
    { "SetHeartBeat", 0x1203, 0x03, 0x12, SIG_VOID, 1, sig_tp_75 },
    { "DelHeartBeat", 0x1303, 0x03, 0x13, SIG_VOID, 1, sig_tp_76 },
    { "ClrHeartBeat", 0x1403, 0x03, 0x14, SIG_VOID, 0, 0 },
    { "SysFailMgr", 0x1503, 0x03, 0x15, SIG_VOID, 2, sig_tp_78 },
    { "GetAddr", 0x1603, 0x03, 0x16, SIG_PTR4, 1, sig_tp_79 },
    { "InitMouse", 0x1803, 0x03, 0x18, SIG_VOID, 1, sig_tp_80 },
    { "SetMouse", 0x1903, 0x03, 0x19, SIG_VOID, 1, sig_tp_81 },
    { "HomeMouse", 0x1A03, 0x03, 0x1A, SIG_VOID, 0, 0 },
    { "ClearMouse", 0x1B03, 0x03, 0x1B, SIG_VOID, 0, 0 },
    { "ClampMouse", 0x1C03, 0x03, 0x1C, SIG_VOID, 4, sig_tp_84 },
    { "PosMouse", 0x1E03, 0x03, 0x1E, SIG_VOID, 2, sig_tp_85 },
    { "ServeMouse", 0x1F03, 0x03, 0x1F, SIG_W2, 0, 0 },
    { "GetNewID", 0x2003, 0x03, 0x20, SIG_W2, 1, sig_tp_87 },
    { "DeleteID", 0x2103, 0x03, 0x21, SIG_VOID, 1, sig_tp_88 },
    { "StatusID", 0x2203, 0x03, 0x22, SIG_VOID, 1, sig_tp_89 },
    { "IntSource", 0x2303, 0x03, 0x23, SIG_VOID, 1, sig_tp_90 },
    { "GetTick", 0x2503, 0x03, 0x25, SIG_L4, 0, 0 },
    { "PackBytes", 0x2603, 0x03, 0x26, SIG_W2, 4, sig_tp_92 },
    { "UnPackBytes", 0x2703, 0x03, 0x27, SIG_W2, 4, sig_tp_93 },
    { "Munger", 0x2803, 0x03, 0x28, SIG_W2, 7, sig_tp_94 },
    { "GetIRQEnable", 0x2903, 0x03, 0x29, SIG_W2, 0, 0 },
    { "SetAbsClamp", 0x2A03, 0x03, 0x2A, SIG_VOID, 4, sig_tp_96 },
    { "SysBeep", 0x2C03, 0x03, 0x2C, SIG_VOID, 0, 0 },
    { "AddToQueue", 0x2E03, 0x03, 0x2E, SIG_VOID, 2, sig_tp_98 },
    { "DeleteFromQueue", 0x2F03, 0x03, 0x2F, SIG_VOID, 2, sig_tp_99 },
    { "SetInterruptState", 0x3003, 0x03, 0x30, SIG_VOID, 2, sig_tp_100 },
    { "GetInterruptState", 0x3103, 0x03, 0x31, SIG_VOID, 2, sig_tp_101 },
    { "GetIntStateRecSize", 0x3203, 0x03, 0x32, SIG_W2, 0, 0 },
    { "GetCodeResConverter", 0x3403, 0x03, 0x34, SIG_PTR4, 0, 0 },
    { "ConvSeconds", 0x3703, 0x03, 0x37, SIG_L4, 3, sig_tp_104 },
    { "SysBeep2", 0x3803, 0x03, 0x38, SIG_VOID, 1, sig_tp_105 },
    { "VersionString", 0x3903, 0x03, 0x39, SIG_VOID, 3, sig_tp_106 },
    { "WaitUntil", 0x3A03, 0x03, 0x3A, SIG_W2, 2, sig_tp_107 },
    { "StringToText", 0x3B03, 0x03, 0x3B, SIG_L4, 4, sig_tp_108 },
    { "ShowBootInfo", 0x3C03, 0x03, 0x3C, SIG_VOID, 2, sig_tp_109 },
    { "ScanDevices", 0x3D03, 0x03, 0x3D, SIG_W2, 0, 0 },
    { "AlertMessage", 0x3E03, 0x03, 0x3E, SIG_W2, 3, sig_tp_111 },
    { "DoSysPrefs", 0x3F03, 0x03, 0x3F, SIG_W2, 2, sig_tp_112 },
    { "QDBootInit", 0x0104, 0x04, 0x01, SIG_VOID, 0, 0 },
    { "QDStartUp", 0x0204, 0x04, 0x02, SIG_VOID, 4, sig_tp_114 },
    { "QDShutDown", 0x0304, 0x04, 0x03, SIG_VOID, 0, 0 },
    { "QDVersion", 0x0404, 0x04, 0x04, SIG_W2, 0, 0 },
    { "QDReset", 0x0504, 0x04, 0x05, SIG_VOID, 0, 0 },
    { "QDStatus", 0x0604, 0x04, 0x06, SIG_BOOL2, 0, 0 },
    { "GetAddress", 0x0904, 0x04, 0x09, SIG_PTR4, 1, sig_tp_119 },
    { "GrafOn", 0x0A04, 0x04, 0x0A, SIG_VOID, 0, 0 },
    { "GrafOff", 0x0B04, 0x04, 0x0B, SIG_VOID, 0, 0 },
    { "GetStandardSCB", 0x0C04, 0x04, 0x0C, SIG_W2, 0, 0 },
    { "InitColorTable", 0x0D04, 0x04, 0x0D, SIG_VOID, 1, sig_tp_123 },
    { "SetColorTable", 0x0E04, 0x04, 0x0E, SIG_VOID, 2, sig_tp_124 },
    { "GetColorTable", 0x0F04, 0x04, 0x0F, SIG_VOID, 2, sig_tp_125 },
    { "SetColorEntry", 0x1004, 0x04, 0x10, SIG_VOID, 3, sig_tp_126 },
    { "GetColorEntry", 0x1104, 0x04, 0x11, SIG_W2, 2, sig_tp_127 },
    { "SetSCB", 0x1204, 0x04, 0x12, SIG_VOID, 2, sig_tp_128 },
    { "GetSCB", 0x1304, 0x04, 0x13, SIG_W2, 1, sig_tp_129 },
    { "SetAllSCBs", 0x1404, 0x04, 0x14, SIG_VOID, 1, sig_tp_130 },
    { "ClearScreen", 0x1504, 0x04, 0x15, SIG_VOID, 1, sig_tp_131 },
    { "SetMasterSCB", 0x1604, 0x04, 0x16, SIG_VOID, 1, sig_tp_132 },
    { "GetMasterSCB", 0x1704, 0x04, 0x17, SIG_W2, 0, 0 },
    { "OpenPort", 0x1804, 0x04, 0x18, SIG_VOID, 1, sig_tp_134 },
    { "InitPort", 0x1904, 0x04, 0x19, SIG_VOID, 1, sig_tp_135 },
    { "ClosePort", 0x1A04, 0x04, 0x1A, SIG_VOID, 1, sig_tp_136 },
    { "SetPort", 0x1B04, 0x04, 0x1B, SIG_VOID, 1, sig_tp_137 },
    { "GetPort", 0x1C04, 0x04, 0x1C, SIG_PTR4, 0, 0 },
    { "SetPortLoc", 0x1D04, 0x04, 0x1D, SIG_VOID, 1, sig_tp_139 },
    { "GetPortLoc", 0x1E04, 0x04, 0x1E, SIG_VOID, 1, sig_tp_140 },
    { "SetPortRect", 0x1F04, 0x04, 0x1F, SIG_VOID, 1, sig_tp_141 },
    { "GetPortRect", 0x2004, 0x04, 0x20, SIG_VOID, 1, sig_tp_142 },
    { "SetPortSize", 0x2104, 0x04, 0x21, SIG_VOID, 2, sig_tp_143 },
    { "MovePortTo", 0x2204, 0x04, 0x22, SIG_VOID, 2, sig_tp_144 },
    { "SetOrigin", 0x2304, 0x04, 0x23, SIG_VOID, 2, sig_tp_145 },
    { "SetClip", 0x2404, 0x04, 0x24, SIG_VOID, 1, sig_tp_146 },
    { "GetClip", 0x2504, 0x04, 0x25, SIG_VOID, 1, sig_tp_147 },
    { "ClipRect", 0x2604, 0x04, 0x26, SIG_VOID, 1, sig_tp_148 },
    { "HidePen", 0x2704, 0x04, 0x27, SIG_VOID, 0, 0 },
    { "ShowPen", 0x2804, 0x04, 0x28, SIG_VOID, 0, 0 },
    { "GetPen", 0x2904, 0x04, 0x29, SIG_VOID, 1, sig_tp_151 },
    { "SetPenState", 0x2A04, 0x04, 0x2A, SIG_VOID, 1, sig_tp_152 },
    { "GetPenState", 0x2B04, 0x04, 0x2B, SIG_VOID, 1, sig_tp_153 },
    { "SetPenSize", 0x2C04, 0x04, 0x2C, SIG_VOID, 2, sig_tp_154 },
    { "GetPenSize", 0x2D04, 0x04, 0x2D, SIG_VOID, 1, sig_tp_155 },
    { "SetPenMode", 0x2E04, 0x04, 0x2E, SIG_VOID, 1, sig_tp_156 },
    { "GetPenMode", 0x2F04, 0x04, 0x2F, SIG_W2, 0, 0 },
    { "SetPenPat", 0x3004, 0x04, 0x30, SIG_VOID, 1, sig_tp_158 },
    { "GetPenPat", 0x3104, 0x04, 0x31, SIG_VOID, 1, sig_tp_159 },
    { "SetPenMask", 0x3204, 0x04, 0x32, SIG_VOID, 1, sig_tp_160 },
    { "GetPenMask", 0x3304, 0x04, 0x33, SIG_VOID, 1, sig_tp_161 },
    { "SetBackPat", 0x3404, 0x04, 0x34, SIG_VOID, 1, sig_tp_162 },
    { "GetBackPat", 0x3504, 0x04, 0x35, SIG_VOID, 1, sig_tp_163 },
    { "PenNormal", 0x3604, 0x04, 0x36, SIG_VOID, 0, 0 },
    { "SetSolidPenPat", 0x3704, 0x04, 0x37, SIG_VOID, 1, sig_tp_165 },
    { "SetSolidBackPat", 0x3804, 0x04, 0x38, SIG_VOID, 1, sig_tp_166 },
    { "SolidPattern", 0x3904, 0x04, 0x39, SIG_VOID, 2, sig_tp_167 },
    { "MoveTo", 0x3A04, 0x04, 0x3A, SIG_VOID, 2, sig_tp_168 },
    { "Move", 0x3B04, 0x04, 0x3B, SIG_VOID, 2, sig_tp_169 },
    { "LineTo", 0x3C04, 0x04, 0x3C, SIG_VOID, 2, sig_tp_170 },
    { "Line", 0x3D04, 0x04, 0x3D, SIG_VOID, 2, sig_tp_171 },
    { "SetPicSave", 0x3E04, 0x04, 0x3E, SIG_VOID, 1, sig_tp_172 },
    { "GetPicSave", 0x3F04, 0x04, 0x3F, SIG_REC4, 0, 0 },
    { "SetRgnSave", 0x4004, 0x04, 0x40, SIG_VOID, 1, sig_tp_174 },
    { "GetRgnSave", 0x4104, 0x04, 0x41, SIG_L4, 0, 0 },
    { "SetPolySave", 0x4204, 0x04, 0x42, SIG_VOID, 1, sig_tp_176 },
    { "GetPolySave", 0x4304, 0x04, 0x43, SIG_L4, 0, 0 },
    { "SetGrafProcs", 0x4404, 0x04, 0x44, SIG_VOID, 1, sig_tp_178 },
    { "GetGrafProcs", 0x4504, 0x04, 0x45, SIG_PTR4, 0, 0 },
    { "SetUserField", 0x4604, 0x04, 0x46, SIG_VOID, 1, sig_tp_180 },
    { "GetUserField", 0x4704, 0x04, 0x47, SIG_REC4, 0, 0 },
    { "SetSysField", 0x4804, 0x04, 0x48, SIG_VOID, 1, sig_tp_182 },
    { "GetSysField", 0x4904, 0x04, 0x49, SIG_REC4, 0, 0 },
    { "SetRect", 0x4A04, 0x04, 0x4A, SIG_VOID, 5, sig_tp_184 },
    { "OffsetRect", 0x4B04, 0x04, 0x4B, SIG_VOID, 3, sig_tp_185 },
    { "InsetRect", 0x4C04, 0x04, 0x4C, SIG_VOID, 3, sig_tp_186 },
    { "SectRect", 0x4D04, 0x04, 0x4D, SIG_BOOL2, 3, sig_tp_187 },
    { "UnionRect", 0x4E04, 0x04, 0x4E, SIG_VOID, 3, sig_tp_188 },
    { "PtInRect", 0x4F04, 0x04, 0x4F, SIG_BOOL2, 2, sig_tp_189 },
    { "Pt2Rect", 0x5004, 0x04, 0x50, SIG_VOID, 3, sig_tp_190 },
    { "EqualRect", 0x5104, 0x04, 0x51, SIG_BOOL2, 2, sig_tp_191 },
    { "NotEmptyRect", 0x5204, 0x04, 0x52, SIG_BOOL2, 1, sig_tp_192 },
    { "FrameRect", 0x5304, 0x04, 0x53, SIG_VOID, 1, sig_tp_193 },
    { "PaintRect", 0x5404, 0x04, 0x54, SIG_VOID, 1, sig_tp_194 },
    { "EraseRect", 0x5504, 0x04, 0x55, SIG_VOID, 1, sig_tp_195 },
    { "InvertRect", 0x5604, 0x04, 0x56, SIG_VOID, 1, sig_tp_196 },
    { "FillRect", 0x5704, 0x04, 0x57, SIG_VOID, 2, sig_tp_197 },
    { "FrameOval", 0x5804, 0x04, 0x58, SIG_VOID, 1, sig_tp_198 },
    { "PaintOval", 0x5904, 0x04, 0x59, SIG_VOID, 1, sig_tp_199 },
    { "EraseOval", 0x5A04, 0x04, 0x5A, SIG_VOID, 1, sig_tp_200 },
    { "InvertOval", 0x5B04, 0x04, 0x5B, SIG_VOID, 1, sig_tp_201 },
    { "FillOval", 0x5C04, 0x04, 0x5C, SIG_VOID, 2, sig_tp_202 },
    { "FrameRRect", 0x5D04, 0x04, 0x5D, SIG_VOID, 3, sig_tp_203 },
    { "PaintRRect", 0x5E04, 0x04, 0x5E, SIG_VOID, 3, sig_tp_204 },
    { "EraseRRect", 0x5F04, 0x04, 0x5F, SIG_VOID, 3, sig_tp_205 },
    { "InvertRRect", 0x6004, 0x04, 0x60, SIG_VOID, 3, sig_tp_206 },
    { "FillRRect", 0x6104, 0x04, 0x61, SIG_VOID, 4, sig_tp_207 },
    { "FrameArc", 0x6204, 0x04, 0x62, SIG_VOID, 3, sig_tp_208 },
    { "PaintArc", 0x6304, 0x04, 0x63, SIG_VOID, 3, sig_tp_209 },
    { "EraseArc", 0x6404, 0x04, 0x64, SIG_VOID, 3, sig_tp_210 },
    { "InvertArc", 0x6504, 0x04, 0x65, SIG_VOID, 3, sig_tp_211 },
    { "FillArc", 0x6604, 0x04, 0x66, SIG_VOID, 4, sig_tp_212 },
    { "NewRgn", 0x6704, 0x04, 0x67, SIG_REC4, 0, 0 },
    { "DisposeRgn", 0x6804, 0x04, 0x68, SIG_VOID, 1, sig_tp_214 },
    { "CopyRgn", 0x6904, 0x04, 0x69, SIG_VOID, 2, sig_tp_215 },
    { "SetEmptyRgn", 0x6A04, 0x04, 0x6A, SIG_VOID, 1, sig_tp_216 },
    { "SetRectRgn", 0x6B04, 0x04, 0x6B, SIG_VOID, 5, sig_tp_217 },
    { "RectRgn", 0x6C04, 0x04, 0x6C, SIG_VOID, 2, sig_tp_218 },
    { "OpenRgn", 0x6D04, 0x04, 0x6D, SIG_VOID, 0, 0 },
    { "CloseRgn", 0x6E04, 0x04, 0x6E, SIG_VOID, 1, sig_tp_220 },
    { "OffsetRgn", 0x6F04, 0x04, 0x6F, SIG_VOID, 3, sig_tp_221 },
    { "InsetRgn", 0x7004, 0x04, 0x70, SIG_VOID, 3, sig_tp_222 },
    { "SectRgn", 0x7104, 0x04, 0x71, SIG_VOID, 3, sig_tp_223 },
    { "UnionRgn", 0x7204, 0x04, 0x72, SIG_VOID, 3, sig_tp_224 },
    { "DiffRgn", 0x7304, 0x04, 0x73, SIG_VOID, 3, sig_tp_225 },
    { "XorRgn", 0x7404, 0x04, 0x74, SIG_VOID, 3, sig_tp_226 },
    { "PtInRgn", 0x7504, 0x04, 0x75, SIG_BOOL2, 2, sig_tp_227 },
    { "RectInRgn", 0x7604, 0x04, 0x76, SIG_BOOL2, 2, sig_tp_228 },
    { "EqualRgn", 0x7704, 0x04, 0x77, SIG_BOOL2, 2, sig_tp_229 },
    { "EmptyRgn", 0x7804, 0x04, 0x78, SIG_BOOL2, 1, sig_tp_230 },
    { "FrameRgn", 0x7904, 0x04, 0x79, SIG_VOID, 1, sig_tp_231 },
    { "PaintRgn", 0x7A04, 0x04, 0x7A, SIG_VOID, 1, sig_tp_232 },
    { "EraseRgn", 0x7B04, 0x04, 0x7B, SIG_VOID, 1, sig_tp_233 },
    { "InvertRgn", 0x7C04, 0x04, 0x7C, SIG_VOID, 1, sig_tp_234 },
    { "FillRgn", 0x7D04, 0x04, 0x7D, SIG_VOID, 2, sig_tp_235 },
    { "ScrollRect", 0x7E04, 0x04, 0x7E, SIG_VOID, 4, sig_tp_236 },
    { "PaintPixels", 0x7F04, 0x04, 0x7F, SIG_VOID, 1, sig_tp_237 },
    { "AddPt", 0x8004, 0x04, 0x80, SIG_VOID, 2, sig_tp_238 },
    { "SubPt", 0x8104, 0x04, 0x81, SIG_VOID, 2, sig_tp_239 },
    { "SetPt", 0x8204, 0x04, 0x82, SIG_VOID, 3, sig_tp_240 },
    { "EqualPt", 0x8304, 0x04, 0x83, SIG_BOOL2, 2, sig_tp_241 },
    { "LocalToGlobal", 0x8404, 0x04, 0x84, SIG_VOID, 1, sig_tp_242 },
    { "GlobalToLocal", 0x8504, 0x04, 0x85, SIG_VOID, 1, sig_tp_243 },
    { "Random", 0x8604, 0x04, 0x86, SIG_W2, 0, 0 },
    { "SetRandSeed", 0x8704, 0x04, 0x87, SIG_VOID, 1, sig_tp_245 },
    { "GetPixel", 0x8804, 0x04, 0x88, SIG_W2, 2, sig_tp_246 },
    { "ScalePt", 0x8904, 0x04, 0x89, SIG_VOID, 3, sig_tp_247 },
    { "MapPt", 0x8A04, 0x04, 0x8A, SIG_VOID, 3, sig_tp_248 },
    { "MapRect", 0x8B04, 0x04, 0x8B, SIG_VOID, 3, sig_tp_249 },
    { "MapRgn", 0x8C04, 0x04, 0x8C, SIG_VOID, 3, sig_tp_250 },
    { "SetStdProcs", 0x8D04, 0x04, 0x8D, SIG_VOID, 1, sig_tp_251 },
    { "SetCursor", 0x8E04, 0x04, 0x8E, SIG_VOID, 1, sig_tp_252 },
    { "GetCursorAdr", 0x8F04, 0x04, 0x8F, SIG_PTR4, 0, 0 },
    { "HideCursor", 0x9004, 0x04, 0x90, SIG_VOID, 0, 0 },
    { "ShowCursor", 0x9104, 0x04, 0x91, SIG_VOID, 0, 0 },
    { "ObscureCursor", 0x9204, 0x04, 0x92, SIG_VOID, 0, 0 },
    { "SetFont", 0x9404, 0x04, 0x94, SIG_VOID, 1, sig_tp_257 },
    { "GetFont", 0x9504, 0x04, 0x95, SIG_REC4, 0, 0 },
    { "GetFontInfo", 0x9604, 0x04, 0x96, SIG_VOID, 1, sig_tp_259 },
    { "GetFontGlobals", 0x9704, 0x04, 0x97, SIG_VOID, 1, sig_tp_260 },
    { "SetFontFlags", 0x9804, 0x04, 0x98, SIG_VOID, 1, sig_tp_261 },
    { "GetFontFlags", 0x9904, 0x04, 0x99, SIG_W2, 0, 0 },
    { "SetTextFace", 0x9A04, 0x04, 0x9A, SIG_VOID, 1, sig_tp_263 },
    { "GetTextFace", 0x9B04, 0x04, 0x9B, SIG_REC4, 0, 0 },
    { "SetTextMode", 0x9C04, 0x04, 0x9C, SIG_VOID, 1, sig_tp_265 },
    { "GetTextMode", 0x9D04, 0x04, 0x9D, SIG_W2, 0, 0 },
    { "SetSpaceExtra", 0x9E04, 0x04, 0x9E, SIG_VOID, 1, sig_tp_267 },
    { "GetSpaceExtra", 0x9F04, 0x04, 0x9F, SIG_L4, 0, 0 },
    { "SetForeColor", 0xA004, 0x04, 0xA0, SIG_VOID, 1, sig_tp_269 },
    { "GetForeColor", 0xA104, 0x04, 0xA1, SIG_W2, 0, 0 },
    { "SetBackColor", 0xA204, 0x04, 0xA2, SIG_VOID, 1, sig_tp_271 },
    { "GetBackColor", 0xA304, 0x04, 0xA3, SIG_W2, 0, 0 },
    { "DrawChar", 0xA404, 0x04, 0xA4, SIG_VOID, 1, sig_tp_273 },
    { "DrawString", 0xA504, 0x04, 0xA5, SIG_VOID, 1, sig_tp_274 },
    { "DrawCString", 0xA604, 0x04, 0xA6, SIG_VOID, 1, sig_tp_275 },
    { "DrawText", 0xA704, 0x04, 0xA7, SIG_VOID, 2, sig_tp_276 },
    { "CharWidth", 0xA804, 0x04, 0xA8, SIG_W2, 1, sig_tp_277 },
    { "StringWidth", 0xA904, 0x04, 0xA9, SIG_W2, 1, sig_tp_278 },
    { "CStringWidth", 0xAA04, 0x04, 0xAA, SIG_W2, 1, sig_tp_279 },
    { "TextWidth", 0xAB04, 0x04, 0xAB, SIG_W2, 2, sig_tp_280 },
    { "CharBounds", 0xAC04, 0x04, 0xAC, SIG_VOID, 2, sig_tp_281 },
    { "StringBounds", 0xAD04, 0x04, 0xAD, SIG_VOID, 2, sig_tp_282 },
    { "CStringBounds", 0xAE04, 0x04, 0xAE, SIG_VOID, 2, sig_tp_283 },
    { "TextBounds", 0xAF04, 0x04, 0xAF, SIG_VOID, 3, sig_tp_284 },
    { "SetArcRot", 0xB004, 0x04, 0xB0, SIG_VOID, 1, sig_tp_285 },
    { "GetArcRot", 0xB104, 0x04, 0xB1, SIG_W2, 0, 0 },
    { "SetSysFont", 0xB204, 0x04, 0xB2, SIG_VOID, 1, sig_tp_287 },
    { "GetSysFont", 0xB304, 0x04, 0xB3, SIG_REC4, 0, 0 },
    { "SetVisRgn", 0xB404, 0x04, 0xB4, SIG_VOID, 1, sig_tp_289 },
    { "GetVisRgn", 0xB504, 0x04, 0xB5, SIG_VOID, 1, sig_tp_290 },
    { "SetIntUse", 0xB604, 0x04, 0xB6, SIG_VOID, 1, sig_tp_291 },
    { "OpenPicture", 0xB704, 0x04, 0xB7, SIG_REC4, 1, sig_tp_292 },
    { "PicComment", 0xB804, 0x04, 0xB8, SIG_VOID, 3, sig_tp_293 },
    { "ClosePicture", 0xB904, 0x04, 0xB9, SIG_VOID, 0, 0 },
    { "DrawPicture", 0xBA04, 0x04, 0xBA, SIG_VOID, 2, sig_tp_295 },
    { "KillPicture", 0xBB04, 0x04, 0xBB, SIG_VOID, 1, sig_tp_296 },
    { "FramePoly", 0xBC04, 0x04, 0xBC, SIG_VOID, 1, sig_tp_297 },
    { "PaintPoly", 0xBD04, 0x04, 0xBD, SIG_VOID, 1, sig_tp_298 },
    { "ErasePoly", 0xBE04, 0x04, 0xBE, SIG_VOID, 1, sig_tp_299 },
    { "InvertPoly", 0xBF04, 0x04, 0xBF, SIG_VOID, 1, sig_tp_300 },
    { "FillPoly", 0xC004, 0x04, 0xC0, SIG_VOID, 2, sig_tp_301 },
    { "OpenPoly", 0xC104, 0x04, 0xC1, SIG_REC4, 0, 0 },
    { "ClosePoly", 0xC204, 0x04, 0xC2, SIG_VOID, 0, 0 },
    { "KillPoly", 0xC304, 0x04, 0xC3, SIG_VOID, 1, sig_tp_304 },
    { "OffsetPoly", 0xC404, 0x04, 0xC4, SIG_VOID, 3, sig_tp_305 },
    { "MapPoly", 0xC504, 0x04, 0xC5, SIG_VOID, 3, sig_tp_306 },
    { "SetClipHandle", 0xC604, 0x04, 0xC6, SIG_VOID, 1, sig_tp_307 },
    { "GetClipHandle", 0xC704, 0x04, 0xC7, SIG_REC4, 0, 0 },
    { "SetVisHandle", 0xC804, 0x04, 0xC8, SIG_VOID, 1, sig_tp_309 },
    { "GetVisHandle", 0xC904, 0x04, 0xC9, SIG_REC4, 0, 0 },
    { "InitCursor", 0xCA04, 0x04, 0xCA, SIG_VOID, 0, 0 },
    { "SetBufDims", 0xCB04, 0x04, 0xCB, SIG_VOID, 3, sig_tp_312 },
    { "ForceBufDims", 0xCC04, 0x04, 0xCC, SIG_VOID, 3, sig_tp_313 },
    { "SaveBufDims", 0xCD04, 0x04, 0xCD, SIG_VOID, 1, sig_tp_314 },
    { "RestoreBufDims", 0xCE04, 0x04, 0xCE, SIG_VOID, 1, sig_tp_315 },
    { "GetFGSize", 0xCF04, 0x04, 0xCF, SIG_W2, 0, 0 },
    { "SetFontID", 0xD004, 0x04, 0xD0, SIG_VOID, 1, sig_tp_317 },
    { "GetFontID", 0xD104, 0x04, 0xD1, SIG_L4, 0, 0 },
    { "SetTextSize", 0xD204, 0x04, 0xD2, SIG_VOID, 1, sig_tp_319 },
    { "GetTextSize", 0xD304, 0x04, 0xD3, SIG_W2, 0, 0 },
    { "SetCharExtra", 0xD404, 0x04, 0xD4, SIG_VOID, 1, sig_tp_321 },
    { "GetCharExtra", 0xD504, 0x04, 0xD5, SIG_L4, 0, 0 },
    { "PPToPort", 0xD604, 0x04, 0xD6, SIG_VOID, 5, sig_tp_323 },
    { "InflateTextBuffer", 0xD704, 0x04, 0xD7, SIG_VOID, 2, sig_tp_324 },
    { "GetROMFont", 0xD804, 0x04, 0xD8, SIG_VOID, 1, sig_tp_325 },
    { "GetRomFont", 0xD804, 0x04, 0xD8, SIG_VOID, 1, sig_tp_326 },
    { "GetFontLore", 0xD904, 0x04, 0xD9, SIG_W2, 2, sig_tp_327 },
    { "Get640Colors", 0xDA04, 0x04, 0xDA, SIG_PTR4, 0, 0 },
    { "Set640Color", 0xDB04, 0x04, 0xDB, SIG_VOID, 1, sig_tp_329 },
    { "DeskBootInit", 0x0105, 0x05, 0x01, SIG_VOID, 0, 0 },
    { "DeskStartUp", 0x0205, 0x05, 0x02, SIG_VOID, 0, 0 },
    { "DeskShutDown", 0x0305, 0x05, 0x03, SIG_VOID, 0, 0 },
    { "DeskVersion", 0x0405, 0x05, 0x04, SIG_W2, 0, 0 },
    { "DeskReset", 0x0505, 0x05, 0x05, SIG_VOID, 0, 0 },
    { "DeskStatus", 0x0605, 0x05, 0x06, SIG_BOOL2, 0, 0 },
    { "SaveScrn", 0x0905, 0x05, 0x09, SIG_VOID, 0, 0 },
    { "RestScrn", 0x0A05, 0x05, 0x0A, SIG_VOID, 0, 0 },
    { "SaveAll", 0x0B05, 0x05, 0x0B, SIG_VOID, 0, 0 },
    { "RestAll", 0x0C05, 0x05, 0x0C, SIG_VOID, 0, 0 },
    { "InstallNDA", 0x0E05, 0x05, 0x0E, SIG_VOID, 1, sig_tp_340 },
    { "InstallCDA", 0x0F05, 0x05, 0x0F, SIG_VOID, 1, sig_tp_341 },
    { "ChooseCDA", 0x1105, 0x05, 0x11, SIG_VOID, 0, 0 },
    { "SetDAStrPtr", 0x1305, 0x05, 0x13, SIG_VOID, 2, sig_tp_343 },
    { "GetDAStrPtr", 0x1405, 0x05, 0x14, SIG_PTR4, 0, 0 },
    { "OpenNDA", 0x1505, 0x05, 0x15, SIG_W2, 1, sig_tp_345 },
    { "CloseNDA", 0x1605, 0x05, 0x16, SIG_VOID, 1, sig_tp_346 },
    { "SystemClick", 0x1705, 0x05, 0x17, SIG_VOID, 3, sig_tp_347 },
    { "SystemEdit", 0x1805, 0x05, 0x18, SIG_BOOL2, 1, sig_tp_348 },
    { "SystemTask", 0x1905, 0x05, 0x19, SIG_VOID, 0, 0 },
    { "SystemEvent", 0x1A05, 0x05, 0x1A, SIG_BOOL2, 5, sig_tp_350 },
    { "GetNumNDAs", 0x1B05, 0x05, 0x1B, SIG_W2, 0, 0 },
    { "CloseNDAByWinPtr", 0x1C05, 0x05, 0x1C, SIG_VOID, 1, sig_tp_352 },
    { "CloseNDAbyWinPtr", 0x1C05, 0x05, 0x1C, SIG_VOID, 1, sig_tp_353 },
    { "CloseAllNDAs", 0x1D05, 0x05, 0x1D, SIG_VOID, 0, 0 },
    { "FixAppleMenu", 0x1E05, 0x05, 0x1E, SIG_VOID, 1, sig_tp_355 },
    { "AddToRunQ", 0x1F05, 0x05, 0x1F, SIG_VOID, 1, sig_tp_356 },
    { "RemoveFromRunQ", 0x2005, 0x05, 0x20, SIG_VOID, 1, sig_tp_357 },
    { "RemoveCDA", 0x2105, 0x05, 0x21, SIG_VOID, 1, sig_tp_358 },
    { "RemoveNDA", 0x2205, 0x05, 0x22, SIG_VOID, 1, sig_tp_359 },
    { "GetDeskAccInfo", 0x2305, 0x05, 0x23, SIG_VOID, 4, sig_tp_360 },
    { "CallDeskAcc", 0x2405, 0x05, 0x24, SIG_W2, 4, sig_tp_361 },
    { "GetDeskGlobal", 0x2505, 0x05, 0x25, SIG_L4, 1, sig_tp_362 },
    { "EMBootInit", 0x0106, 0x06, 0x01, SIG_VOID, 0, 0 },
    { "EMStartUp", 0x0206, 0x06, 0x02, SIG_VOID, 7, sig_tp_364 },
    { "EMShutDown", 0x0306, 0x06, 0x03, SIG_VOID, 0, 0 },
    { "EMVersion", 0x0406, 0x06, 0x04, SIG_W2, 0, 0 },
    { "EMReset", 0x0506, 0x06, 0x05, SIG_VOID, 0, 0 },
    { "EMStatus", 0x0606, 0x06, 0x06, SIG_BOOL2, 0, 0 },
    { "DoWindows", 0x0906, 0x06, 0x09, SIG_W2, 0, 0 },
    { "GetNextEvent", 0x0A06, 0x06, 0x0A, SIG_BOOL2, 2, sig_tp_370 },
    { "EventAvail", 0x0B06, 0x06, 0x0B, SIG_BOOL2, 2, sig_tp_371 },
    { "GetMouse", 0x0C06, 0x06, 0x0C, SIG_VOID, 1, sig_tp_372 },
    { "Button", 0x0D06, 0x06, 0x0D, SIG_BOOL2, 1, sig_tp_373 },
    { "StillDown", 0x0E06, 0x06, 0x0E, SIG_BOOL2, 1, sig_tp_374 },
    { "WaitMouseUp", 0x0F06, 0x06, 0x0F, SIG_BOOL2, 1, sig_tp_375 },
    { "TickCount", 0x1006, 0x06, 0x10, SIG_L4, 0, 0 },
    { "GetDblTime", 0x1106, 0x06, 0x11, SIG_L4, 0, 0 },
    { "GetCaretTime", 0x1206, 0x06, 0x12, SIG_L4, 0, 0 },
    { "SetSwitch", 0x1306, 0x06, 0x13, SIG_VOID, 0, 0 },
    { "PostEvent", 0x1406, 0x06, 0x14, SIG_W2, 2, sig_tp_380 },
    { "FlushEvents", 0x1506, 0x06, 0x15, SIG_W2, 2, sig_tp_381 },
    { "GetOSEvent", 0x1606, 0x06, 0x16, SIG_BOOL2, 2, sig_tp_382 },
    { "OSEventAvail", 0x1706, 0x06, 0x17, SIG_BOOL2, 2, sig_tp_383 },
    { "SetEventMask", 0x1806, 0x06, 0x18, SIG_VOID, 1, sig_tp_384 },
    { "FakeMouse", 0x1906, 0x06, 0x19, SIG_VOID, 5, sig_tp_385 },
    { "SetAutoKeyLimit", 0x1A06, 0x06, 0x1A, SIG_VOID, 1, sig_tp_386 },
    { "GetKeyTranslation", 0x1B06, 0x06, 0x1B, SIG_W2, 0, 0 },
    { "SetKeyTranslation", 0x1C06, 0x06, 0x1C, SIG_VOID, 1, sig_tp_388 },
    { "SchBootInit", 0x0107, 0x07, 0x01, SIG_VOID, 0, 0 },
    { "SchStartUp", 0x0207, 0x07, 0x02, SIG_VOID, 0, 0 },
    { "SchShutDown", 0x0307, 0x07, 0x03, SIG_VOID, 0, 0 },
    { "SchVersion", 0x0407, 0x07, 0x04, SIG_W2, 0, 0 },
    { "SchReset", 0x0507, 0x07, 0x05, SIG_VOID, 0, 0 },
    { "SchStatus", 0x0607, 0x07, 0x06, SIG_BOOL2, 0, 0 },
    { "SchAddTask", 0x0907, 0x07, 0x09, SIG_BOOL2, 1, sig_tp_395 },
    { "SchFlush", 0x0A07, 0x07, 0x0A, SIG_VOID, 0, 0 },
    { "SoundBootInit", 0x0108, 0x08, 0x01, SIG_VOID, 0, 0 },
    { "SoundStartUp", 0x0208, 0x08, 0x02, SIG_VOID, 1, sig_tp_398 },
    { "SoundShutDown", 0x0308, 0x08, 0x03, SIG_VOID, 0, 0 },
    { "SoundVersion", 0x0408, 0x08, 0x04, SIG_W2, 0, 0 },
    { "SoundReset", 0x0508, 0x08, 0x05, SIG_VOID, 0, 0 },
    { "SoundToolStatus", 0x0608, 0x08, 0x06, SIG_BOOL2, 0, 0 },
    { "WriteRamBlock", 0x0908, 0x08, 0x09, SIG_VOID, 3, sig_tp_403 },
    { "ReadRamBlock", 0x0A08, 0x08, 0x0A, SIG_VOID, 3, sig_tp_404 },
    { "GetTableAddress", 0x0B08, 0x08, 0x0B, SIG_PTR4, 0, 0 },
    { "GetSoundVolume", 0x0C08, 0x08, 0x0C, SIG_W2, 1, sig_tp_406 },
    { "SetSoundVolume", 0x0D08, 0x08, 0x0D, SIG_VOID, 2, sig_tp_407 },
    { "FFStartSound", 0x0E08, 0x08, 0x0E, SIG_VOID, 2, sig_tp_408 },
    { "FFStopSound", 0x0F08, 0x08, 0x0F, SIG_VOID, 1, sig_tp_409 },
    { "FFSoundStatus", 0x1008, 0x08, 0x10, SIG_W2, 0, 0 },
    { "FFGeneratorStatus", 0x1108, 0x08, 0x11, SIG_W2, 1, sig_tp_411 },
    { "SetSoundMIRQV", 0x1208, 0x08, 0x12, SIG_VOID, 1, sig_tp_412 },
    { "SetUserSoundIRQV", 0x1308, 0x08, 0x13, SIG_PTR4, 1, sig_tp_413 },
    { "FFSoundDoneStatus", 0x1408, 0x08, 0x14, SIG_BOOL2, 1, sig_tp_414 },
    { "FFSetUpSound", 0x1508, 0x08, 0x15, SIG_VOID, 2, sig_tp_415 },
    { "FFStartPlaying", 0x1608, 0x08, 0x16, SIG_VOID, 1, sig_tp_416 },
    { "SetDOCReg", 0x1708, 0x08, 0x17, SIG_VOID, 1, sig_tp_417 },
    { "ReadDOCReg", 0x1808, 0x08, 0x18, SIG_VOID, 1, sig_tp_418 },
    { "ADBBootInit", 0x0109, 0x09, 0x01, SIG_VOID, 0, 0 },
    { "ADBStartUp", 0x0209, 0x09, 0x02, SIG_VOID, 0, 0 },
    { "ADBShutDown", 0x0309, 0x09, 0x03, SIG_VOID, 0, 0 },
    { "ADBVersion", 0x0409, 0x09, 0x04, SIG_W2, 0, 0 },
    { "ADBReset", 0x0509, 0x09, 0x05, SIG_VOID, 0, 0 },
    { "ADBStatus", 0x0609, 0x09, 0x06, SIG_BOOL2, 0, 0 },
    { "SendInfo", 0x0909, 0x09, 0x09, SIG_VOID, 3, sig_tp_425 },
    { "ReadKeyMicroData", 0x0A09, 0x09, 0x0A, SIG_VOID, 3, sig_tp_426 },
    { "ReadKeyMicroMemory", 0x0B09, 0x09, 0x0B, SIG_VOID, 3, sig_tp_427 },
    { "AsyncADBReceive", 0x0D09, 0x09, 0x0D, SIG_VOID, 2, sig_tp_428 },
    { "SyncADBReceive", 0x0E09, 0x09, 0x0E, SIG_VOID, 3, sig_tp_429 },
    { "AbsOn", 0x0F09, 0x09, 0x0F, SIG_VOID, 0, 0 },
    { "AbsOff", 0x1009, 0x09, 0x10, SIG_VOID, 0, 0 },
    { "ReadAbs", 0x1109, 0x09, 0x11, SIG_W2, 0, 0 },
    { "SetAbsScale", 0x1209, 0x09, 0x12, SIG_VOID, 1, sig_tp_433 },
    { "GetAbsScale", 0x1309, 0x09, 0x13, SIG_VOID, 1, sig_tp_434 },
    { "SRQPoll", 0x1409, 0x09, 0x14, SIG_VOID, 2, sig_tp_435 },
    { "SRQRemove", 0x1509, 0x09, 0x15, SIG_VOID, 1, sig_tp_436 },
    { "ClearSRQTable", 0x1609, 0x09, 0x16, SIG_VOID, 0, 0 },
    { "SANEBootInit", 0x010A, 0x0A, 0x01, SIG_VOID, 0, 0 },
    { "SANEStartUp", 0x020A, 0x0A, 0x02, SIG_VOID, 0, 0 },
    { "SANEShutDown", 0x030A, 0x0A, 0x03, SIG_VOID, 0, 0 },
    { "SANEVersion", 0x040A, 0x0A, 0x04, SIG_W2, 0, 0 },
    { "SANEReset", 0x050A, 0x0A, 0x05, SIG_VOID, 0, 0 },
    { "SANEStatus", 0x060A, 0x0A, 0x06, SIG_W2, 0, 0 },
    { "SANEFP816", 0x090A, 0x0A, 0x09, SIG_VOID, 0, 0 },
    { "SANEDecStr816", 0x0A0A, 0x0A, 0x0A, SIG_VOID, 0, 0 },
    { "SANEElems816", 0x0B0A, 0x0A, 0x0B, SIG_VOID, 0, 0 },
    { "IMBootInit", 0x010B, 0x0B, 0x01, SIG_VOID, 0, 0 },
    { "IMStartUp", 0x020B, 0x0B, 0x02, SIG_VOID, 0, 0 },
    { "IMShutDown", 0x030B, 0x0B, 0x03, SIG_VOID, 0, 0 },
    { "IMVersion", 0x040B, 0x0B, 0x04, SIG_W2, 0, 0 },
    { "IMReset", 0x050B, 0x0B, 0x05, SIG_VOID, 0, 0 },
    { "IMStatus", 0x060B, 0x0B, 0x06, SIG_BOOL2, 0, 0 },
    { "Multiply", 0x090B, 0x0B, 0x09, SIG_REC4, 2, sig_tp_453 },
    { "FixRatio", 0x0E0B, 0x0B, 0x0E, SIG_L4, 2, sig_tp_454 },
    { "FixMul", 0x0F0B, 0x0B, 0x0F, SIG_L4, 2, sig_tp_455 },
    { "FracMul", 0x100B, 0x0B, 0x10, SIG_L4, 2, sig_tp_456 },
    { "FixDiv", 0x110B, 0x0B, 0x11, SIG_L4, 2, sig_tp_457 },
    { "FracDiv", 0x120B, 0x0B, 0x12, SIG_L4, 2, sig_tp_458 },
    { "FixRound", 0x130B, 0x0B, 0x13, SIG_W2, 1, sig_tp_459 },
    { "FracSqrt", 0x140B, 0x0B, 0x14, SIG_L4, 1, sig_tp_460 },
    { "FracCos", 0x150B, 0x0B, 0x15, SIG_L4, 1, sig_tp_461 },
    { "FracSin", 0x160B, 0x0B, 0x16, SIG_L4, 1, sig_tp_462 },
    { "FixATan2", 0x170B, 0x0B, 0x17, SIG_L4, 2, sig_tp_463 },
    { "HiWord", 0x180B, 0x0B, 0x18, SIG_W2, 1, sig_tp_464 },
    { "LoWord", 0x190B, 0x0B, 0x19, SIG_W2, 1, sig_tp_465 },
    { "Long2Fix", 0x1A0B, 0x0B, 0x1A, SIG_L4, 1, sig_tp_466 },
    { "Fix2Long", 0x1B0B, 0x0B, 0x1B, SIG_REC4, 1, sig_tp_467 },
    { "Fix2Frac", 0x1C0B, 0x0B, 0x1C, SIG_L4, 1, sig_tp_468 },
    { "Frac2Fix", 0x1D0B, 0x0B, 0x1D, SIG_L4, 1, sig_tp_469 },
    { "Fix2X", 0x1E0B, 0x0B, 0x1E, SIG_VOID, 2, sig_tp_470 },
    { "Frac2X", 0x1F0B, 0x0B, 0x1F, SIG_VOID, 2, sig_tp_471 },
    { "X2Fix", 0x200B, 0x0B, 0x20, SIG_L4, 1, sig_tp_472 },
    { "X2Frac", 0x210B, 0x0B, 0x21, SIG_L4, 1, sig_tp_473 },
    { "Int2Hex", 0x220B, 0x0B, 0x22, SIG_VOID, 3, sig_tp_474 },
    { "Long2Hex", 0x230B, 0x0B, 0x23, SIG_VOID, 3, sig_tp_475 },
    { "Hex2Int", 0x240B, 0x0B, 0x24, SIG_W2, 2, sig_tp_476 },
    { "Hex2Long", 0x250B, 0x0B, 0x25, SIG_L4, 2, sig_tp_477 },
    { "Int2Dec", 0x260B, 0x0B, 0x26, SIG_VOID, 4, sig_tp_478 },
    { "Long2Dec", 0x270B, 0x0B, 0x27, SIG_VOID, 4, sig_tp_479 },
    { "Dec2Int", 0x280B, 0x0B, 0x28, SIG_W2, 3, sig_tp_480 },
    { "Dec2Long", 0x290B, 0x0B, 0x29, SIG_REC4, 3, sig_tp_481 },
    { "HexIt", 0x2A0B, 0x0B, 0x2A, SIG_L4, 1, sig_tp_482 },
    { "TextBootInit", 0x010C, 0x0C, 0x01, SIG_VOID, 0, 0 },
    { "TextStartUp", 0x020C, 0x0C, 0x02, SIG_VOID, 0, 0 },
    { "TextShutDown", 0x030C, 0x0C, 0x03, SIG_VOID, 0, 0 },
    { "TextVersion", 0x040C, 0x0C, 0x04, SIG_W2, 0, 0 },
    { "TextReset", 0x050C, 0x0C, 0x05, SIG_VOID, 0, 0 },
    { "TextStatus", 0x060C, 0x0C, 0x06, SIG_BOOL2, 0, 0 },
    { "SetInGlobals", 0x090C, 0x0C, 0x09, SIG_VOID, 2, sig_tp_489 },
    { "SetOutGlobals", 0x0A0C, 0x0C, 0x0A, SIG_VOID, 2, sig_tp_490 },
    { "SetErrGlobals", 0x0B0C, 0x0C, 0x0B, SIG_VOID, 2, sig_tp_491 },
    { "GetInGlobals", 0x0C0C, 0x0C, 0x0C, SIG_L4, 0, 0 },
    { "GetOutGlobals", 0x0D0C, 0x0C, 0x0D, SIG_L4, 0, 0 },
    { "GetErrGlobals", 0x0E0C, 0x0C, 0x0E, SIG_L4, 0, 0 },
    { "SetInputDevice", 0x0F0C, 0x0C, 0x0F, SIG_VOID, 2, sig_tp_495 },
    { "SetOutputDevice", 0x100C, 0x0C, 0x10, SIG_VOID, 2, sig_tp_496 },
    { "SetErrorDevice", 0x110C, 0x0C, 0x11, SIG_VOID, 2, sig_tp_497 },
    { "InitTextDev", 0x150C, 0x0C, 0x15, SIG_VOID, 1, sig_tp_498 },
    { "CtlTextDev", 0x160C, 0x0C, 0x16, SIG_VOID, 2, sig_tp_499 },
    { "StatusTextDev", 0x170C, 0x0C, 0x17, SIG_VOID, 2, sig_tp_500 },
    { "WriteChar", 0x180C, 0x0C, 0x18, SIG_VOID, 1, sig_tp_501 },
    { "ErrWriteChar", 0x190C, 0x0C, 0x19, SIG_VOID, 1, sig_tp_502 },
    { "WriteLine", 0x1A0C, 0x0C, 0x1A, SIG_VOID, 1, sig_tp_503 },
    { "ErrWriteLine", 0x1B0C, 0x0C, 0x1B, SIG_VOID, 1, sig_tp_504 },
    { "WriteString", 0x1C0C, 0x0C, 0x1C, SIG_VOID, 1, sig_tp_505 },
    { "ErrWriteString", 0x1D0C, 0x0C, 0x1D, SIG_VOID, 1, sig_tp_506 },
    { "TextWriteBlock", 0x1E0C, 0x0C, 0x1E, SIG_VOID, 3, sig_tp_507 },
    { "ErrWriteBlock", 0x1F0C, 0x0C, 0x1F, SIG_VOID, 3, sig_tp_508 },
    { "WriteCString", 0x200C, 0x0C, 0x20, SIG_VOID, 1, sig_tp_509 },
    { "ErrWriteCString", 0x210C, 0x0C, 0x21, SIG_VOID, 1, sig_tp_510 },
    { "ReadChar", 0x220C, 0x0C, 0x22, SIG_W2, 1, sig_tp_511 },
    { "TextReadBlock", 0x230C, 0x0C, 0x23, SIG_VOID, 4, sig_tp_512 },
    { "ReadLine", 0x240C, 0x0C, 0x24, SIG_W2, 4, sig_tp_513 },
    { "WindBootInit", 0x010E, 0x0E, 0x01, SIG_VOID, 0, 0 },
    { "WindStartUp", 0x020E, 0x0E, 0x02, SIG_VOID, 1, sig_tp_515 },
    { "WindShutDown", 0x030E, 0x0E, 0x03, SIG_VOID, 0, 0 },
    { "WindVersion", 0x040E, 0x0E, 0x04, SIG_W2, 0, 0 },
    { "WindReset", 0x050E, 0x0E, 0x05, SIG_VOID, 0, 0 },
    { "WindStatus", 0x060E, 0x0E, 0x06, SIG_BOOL2, 0, 0 },
    { "NewWindow", 0x090E, 0x0E, 0x09, SIG_PTR4, 1, sig_tp_520 },
    { "CheckUpdate", 0x0A0E, 0x0E, 0x0A, SIG_BOOL2, 1, sig_tp_521 },
    { "CloseWindow", 0x0B0E, 0x0E, 0x0B, SIG_VOID, 1, sig_tp_522 },
    { "Desktop", 0x0C0E, 0x0E, 0x0C, SIG_PTR4, 2, sig_tp_523 },
    { "SetWTitle", 0x0D0E, 0x0E, 0x0D, SIG_VOID, 2, sig_tp_524 },
    { "GetWTitle", 0x0E0E, 0x0E, 0x0E, SIG_PTR4, 1, sig_tp_525 },
    { "SetFrameColor", 0x0F0E, 0x0E, 0x0F, SIG_VOID, 2, sig_tp_526 },
    { "GetFrameColor", 0x100E, 0x0E, 0x10, SIG_VOID, 2, sig_tp_527 },
    { "SelectWindow", 0x110E, 0x0E, 0x11, SIG_VOID, 1, sig_tp_528 },
    { "HideWindow", 0x120E, 0x0E, 0x12, SIG_VOID, 1, sig_tp_529 },
    { "ShowWindow", 0x130E, 0x0E, 0x13, SIG_VOID, 1, sig_tp_530 },
    { "SendBehind", 0x140E, 0x0E, 0x14, SIG_VOID, 2, sig_tp_531 },
    { "FrontWindow", 0x150E, 0x0E, 0x15, SIG_PTR4, 0, 0 },
    { "SetInfoDraw", 0x160E, 0x0E, 0x16, SIG_VOID, 2, sig_tp_533 },
    { "FindWindow", 0x170E, 0x0E, 0x17, SIG_W2, 3, sig_tp_534 },
    { "TrackGoAway", 0x180E, 0x0E, 0x18, SIG_BOOL2, 3, sig_tp_535 },
    { "MoveWindow", 0x190E, 0x0E, 0x19, SIG_VOID, 3, sig_tp_536 },
    { "DragWindow", 0x1A0E, 0x0E, 0x1A, SIG_VOID, 6, sig_tp_537 },
    { "GrowWindow", 0x1B0E, 0x0E, 0x1B, SIG_L4, 5, sig_tp_538 },
    { "SizeWindow", 0x1C0E, 0x0E, 0x1C, SIG_VOID, 3, sig_tp_539 },
    { "TaskMaster", 0x1D0E, 0x0E, 0x1D, SIG_W2, 2, sig_tp_540 },
    { "BeginUpdate", 0x1E0E, 0x0E, 0x1E, SIG_VOID, 1, sig_tp_541 },
    { "EndUpdate", 0x1F0E, 0x0E, 0x1F, SIG_VOID, 1, sig_tp_542 },
    { "GetWMgrPort", 0x200E, 0x0E, 0x20, SIG_PTR4, 0, 0 },
    { "PinRect", 0x210E, 0x0E, 0x21, SIG_REC4, 3, sig_tp_544 },
    { "HiliteWindow", 0x220E, 0x0E, 0x22, SIG_VOID, 2, sig_tp_545 },
    { "ShowHide", 0x230E, 0x0E, 0x23, SIG_VOID, 2, sig_tp_546 },
    { "BringToFront", 0x240E, 0x0E, 0x24, SIG_VOID, 1, sig_tp_547 },
    { "WindNewRes", 0x250E, 0x0E, 0x25, SIG_VOID, 0, 0 },
    { "TrackZoom", 0x260E, 0x0E, 0x26, SIG_BOOL2, 3, sig_tp_549 },
    { "ZoomWindow", 0x270E, 0x0E, 0x27, SIG_VOID, 1, sig_tp_550 },
    { "SetWRefCon", 0x280E, 0x0E, 0x28, SIG_VOID, 2, sig_tp_551 },
    { "GetWRefCon", 0x290E, 0x0E, 0x29, SIG_L4, 1, sig_tp_552 },
    { "GetNextWindow", 0x2A0E, 0x0E, 0x2A, SIG_PTR4, 1, sig_tp_553 },
    { "GetWKind", 0x2B0E, 0x0E, 0x2B, SIG_W2, 1, sig_tp_554 },
    { "GetWFrame", 0x2C0E, 0x0E, 0x2C, SIG_W2, 1, sig_tp_555 },
    { "SetWFrame", 0x2D0E, 0x0E, 0x2D, SIG_VOID, 2, sig_tp_556 },
    { "GetStructRgn", 0x2E0E, 0x0E, 0x2E, SIG_REC4, 1, sig_tp_557 },
    { "GetContentRgn", 0x2F0E, 0x0E, 0x2F, SIG_REC4, 1, sig_tp_558 },
    { "GetUpdateRgn", 0x300E, 0x0E, 0x30, SIG_REC4, 1, sig_tp_559 },
    { "GetDefProc", 0x310E, 0x0E, 0x31, SIG_PTR4, 1, sig_tp_560 },
    { "SetDefProc", 0x320E, 0x0E, 0x32, SIG_VOID, 2, sig_tp_561 },
    { "GetWControls", 0x330E, 0x0E, 0x33, SIG_REC4, 1, sig_tp_562 },
    { "SetOriginMask", 0x340E, 0x0E, 0x34, SIG_VOID, 2, sig_tp_563 },
    { "GetInfoRefCon", 0x350E, 0x0E, 0x35, SIG_L4, 1, sig_tp_564 },
    { "SetInfoRefCon", 0x360E, 0x0E, 0x36, SIG_VOID, 2, sig_tp_565 },
    { "SetZoomRect", 0x380E, 0x0E, 0x38, SIG_VOID, 2, sig_tp_566 },
    { "RefreshDesktop", 0x390E, 0x0E, 0x39, SIG_VOID, 1, sig_tp_567 },
    { "InvalRect", 0x3A0E, 0x0E, 0x3A, SIG_VOID, 1, sig_tp_568 },
    { "InvalRgn", 0x3B0E, 0x0E, 0x3B, SIG_VOID, 1, sig_tp_569 },
    { "ValidRect", 0x3C0E, 0x0E, 0x3C, SIG_VOID, 1, sig_tp_570 },
    { "ValidRgn", 0x3D0E, 0x0E, 0x3D, SIG_VOID, 1, sig_tp_571 },
    { "GetContentOrigin", 0x3E0E, 0x0E, 0x3E, SIG_L4, 1, sig_tp_572 },
    { "SetContentOrigin", 0x3F0E, 0x0E, 0x3F, SIG_VOID, 3, sig_tp_573 },
    { "GetDataSize", 0x400E, 0x0E, 0x40, SIG_L4, 1, sig_tp_574 },
    { "SetDataSize", 0x410E, 0x0E, 0x41, SIG_VOID, 3, sig_tp_575 },
    { "GetMaxGrow", 0x420E, 0x0E, 0x42, SIG_L4, 1, sig_tp_576 },
    { "SetMaxGrow", 0x430E, 0x0E, 0x43, SIG_VOID, 3, sig_tp_577 },
    { "GetScroll", 0x440E, 0x0E, 0x44, SIG_L4, 1, sig_tp_578 },
    { "SetScroll", 0x450E, 0x0E, 0x45, SIG_VOID, 3, sig_tp_579 },
    { "GetPage", 0x460E, 0x0E, 0x46, SIG_L4, 1, sig_tp_580 },
    { "SetPage", 0x470E, 0x0E, 0x47, SIG_VOID, 3, sig_tp_581 },
    { "GetContentDraw", 0x480E, 0x0E, 0x48, SIG_PTR4, 1, sig_tp_582 },
    { "SetContentDraw", 0x490E, 0x0E, 0x49, SIG_VOID, 2, sig_tp_583 },
    { "GetInfoDraw", 0x4A0E, 0x0E, 0x4A, SIG_PTR4, 1, sig_tp_584 },
    { "SetSysWindow", 0x4B0E, 0x0E, 0x4B, SIG_VOID, 1, sig_tp_585 },
    { "GetSysWFlag", 0x4C0E, 0x0E, 0x4C, SIG_BOOL2, 1, sig_tp_586 },
    { "StartDrawing", 0x4D0E, 0x0E, 0x4D, SIG_VOID, 1, sig_tp_587 },
    { "SetWindowIcons", 0x4E0E, 0x0E, 0x4E, SIG_REC4, 1, sig_tp_588 },
    { "GetRectInfo", 0x4F0E, 0x0E, 0x4F, SIG_VOID, 2, sig_tp_589 },
    { "StartInfoDrawing", 0x500E, 0x0E, 0x50, SIG_VOID, 2, sig_tp_590 },
    { "EndInfoDrawing", 0x510E, 0x0E, 0x51, SIG_VOID, 0, 0 },
    { "GetFirstWindow", 0x520E, 0x0E, 0x52, SIG_PTR4, 0, 0 },
    { "WindDragRect", 0x530E, 0x0E, 0x53, SIG_L4, 8, sig_tp_593 },
    { "DrawInfoBar", 0x550E, 0x0E, 0x55, SIG_VOID, 1, sig_tp_594 },
    { "WindowGlobal", 0x560E, 0x0E, 0x56, SIG_W2, 1, sig_tp_595 },
    { "GetWindowMgrGlobals", 0x580E, 0x0E, 0x58, SIG_PTR4, 0, 0 },
    { "AlertWindow", 0x590E, 0x0E, 0x59, SIG_W2, 3, sig_tp_597 },
    { "StartFrameDrawing", 0x5A0E, 0x0E, 0x5A, SIG_VOID, 1, sig_tp_598 },
    { "EndFrameDrawing", 0x5B0E, 0x0E, 0x5B, SIG_VOID, 0, 0 },
    { "ResizeWindow", 0x5C0E, 0x0E, 0x5C, SIG_VOID, 3, sig_tp_600 },
    { "TaskMasterDA", 0x5F0E, 0x0E, 0x5F, SIG_W2, 2, sig_tp_601 },
    { "CompileText", 0x600E, 0x0E, 0x60, SIG_PTR4, 4, sig_tp_602 },
    { "NewWindow2", 0x610E, 0x0E, 0x61, SIG_PTR4, 7, sig_tp_603 },
    { "ErrorWindow", 0x620E, 0x0E, 0x62, SIG_W2, 3, sig_tp_604 },
    { "GetAuxWindInfo", 0x630E, 0x0E, 0x63, SIG_PTR4, 1, sig_tp_605 },
    { "DoModalWindow", 0x640E, 0x0E, 0x64, SIG_L4, 5, sig_tp_606 },
    { "MWGetCtlPart", 0x650E, 0x0E, 0x65, SIG_W2, 0, 0 },
    { "MWSetMenuProc", 0x660E, 0x0E, 0x66, SIG_PTR4, 1, sig_tp_608 },
    { "SetMenuProc", 0x660E, 0x0E, 0x66, SIG_PTR4, 1, sig_tp_609 },
    { "MWStdDrawProc", 0x670E, 0x0E, 0x67, SIG_VOID, 0, 0 },
    { "MWSetUpEditMenu", 0x680E, 0x0E, 0x68, SIG_VOID, 0, 0 },
    { "FindCursorCtl", 0x690E, 0x0E, 0x69, SIG_W2, 4, sig_tp_612 },
    { "ResizeInfoBar", 0x6A0E, 0x0E, 0x6A, SIG_VOID, 3, sig_tp_613 },
    { "HandleDiskInsert", 0x6B0E, 0x0E, 0x6B, SIG_L4, 2, sig_tp_614 },
    { "UpdateWindow", 0x6C0E, 0x0E, 0x6C, SIG_VOID, 2, sig_tp_615 },
    { "MenuBootInit", 0x010F, 0x0F, 0x01, SIG_VOID, 0, 0 },
    { "MenuStartUp", 0x020F, 0x0F, 0x02, SIG_VOID, 2, sig_tp_617 },
    { "MenuShutDown", 0x030F, 0x0F, 0x03, SIG_VOID, 0, 0 },
    { "MenuVersion", 0x040F, 0x0F, 0x04, SIG_W2, 0, 0 },
    { "MenuReset", 0x050F, 0x0F, 0x05, SIG_VOID, 0, 0 },
    { "MenuStatus", 0x060F, 0x0F, 0x06, SIG_BOOL2, 0, 0 },
    { "MenuKey", 0x090F, 0x0F, 0x09, SIG_VOID, 2, sig_tp_622 },
    { "GetMenuBar", 0x0A0F, 0x0F, 0x0A, SIG_REC4, 0, 0 },
    { "MenuRefresh", 0x0B0F, 0x0F, 0x0B, SIG_VOID, 1, sig_tp_624 },
    { "FlashMenuBar", 0x0C0F, 0x0F, 0x0C, SIG_VOID, 0, 0 },
    { "InsertMenu", 0x0D0F, 0x0F, 0x0D, SIG_VOID, 2, sig_tp_626 },
    { "DeleteMenu", 0x0E0F, 0x0F, 0x0E, SIG_VOID, 1, sig_tp_627 },
    { "InsertMItem", 0x0F0F, 0x0F, 0x0F, SIG_VOID, 3, sig_tp_628 },
    { "DeleteMItem", 0x100F, 0x0F, 0x10, SIG_VOID, 1, sig_tp_629 },
    { "GetSysBar", 0x110F, 0x0F, 0x11, SIG_REC4, 0, 0 },
    { "SetSysBar", 0x120F, 0x0F, 0x12, SIG_VOID, 1, sig_tp_631 },
    { "FixMenuBar", 0x130F, 0x0F, 0x13, SIG_W2, 0, 0 },
    { "CountMItems", 0x140F, 0x0F, 0x14, SIG_W2, 1, sig_tp_633 },
    { "NewMenuBar", 0x150F, 0x0F, 0x15, SIG_REC4, 1, sig_tp_634 },
    { "GetMHandle", 0x160F, 0x0F, 0x16, SIG_REC4, 1, sig_tp_635 },
    { "SetBarColors", 0x170F, 0x0F, 0x17, SIG_VOID, 3, sig_tp_636 },
    { "GetBarColors", 0x180F, 0x0F, 0x18, SIG_L4, 0, 0 },
    { "SetMTitleStart", 0x190F, 0x0F, 0x19, SIG_VOID, 1, sig_tp_638 },
    { "GetMTitleStart", 0x1A0F, 0x0F, 0x1A, SIG_W2, 0, 0 },
    { "GetMenuMgrPort", 0x1B0F, 0x0F, 0x1B, SIG_PTR4, 0, 0 },
    { "CalcMenuSize", 0x1C0F, 0x0F, 0x1C, SIG_VOID, 3, sig_tp_641 },
    { "SetMTitleWidth", 0x1D0F, 0x0F, 0x1D, SIG_VOID, 2, sig_tp_642 },
    { "GetMTitleWidth", 0x1E0F, 0x0F, 0x1E, SIG_W2, 1, sig_tp_643 },
    { "SetMenuFlag", 0x1F0F, 0x0F, 0x1F, SIG_VOID, 2, sig_tp_644 },
    { "GetMenuFlag", 0x200F, 0x0F, 0x20, SIG_W2, 1, sig_tp_645 },
    { "SetMenuTitle", 0x210F, 0x0F, 0x21, SIG_VOID, 2, sig_tp_646 },
    { "GetMenuTitle", 0x220F, 0x0F, 0x22, SIG_PTR4, 1, sig_tp_647 },
    { "MenuGlobal", 0x230F, 0x0F, 0x23, SIG_W2, 1, sig_tp_648 },
    { "SetMItem", 0x240F, 0x0F, 0x24, SIG_VOID, 2, sig_tp_649 },
    { "GetMItem", 0x250F, 0x0F, 0x25, SIG_PTR4, 1, sig_tp_650 },
    { "SetMItemFlag", 0x260F, 0x0F, 0x26, SIG_VOID, 2, sig_tp_651 },
    { "GetMItemFlag", 0x270F, 0x0F, 0x27, SIG_W2, 1, sig_tp_652 },
    { "SetMItemBlink", 0x280F, 0x0F, 0x28, SIG_VOID, 1, sig_tp_653 },
    { "MenuNewRes", 0x290F, 0x0F, 0x29, SIG_VOID, 0, 0 },
    { "DrawMenuBar", 0x2A0F, 0x0F, 0x2A, SIG_VOID, 0, 0 },
    { "MenuSelect", 0x2B0F, 0x0F, 0x2B, SIG_VOID, 2, sig_tp_656 },
    { "HiliteMenu", 0x2C0F, 0x0F, 0x2C, SIG_VOID, 2, sig_tp_657 },
    { "NewMenu", 0x2D0F, 0x0F, 0x2D, SIG_REC4, 1, sig_tp_658 },
    { "DisposeMenu", 0x2E0F, 0x0F, 0x2E, SIG_VOID, 1, sig_tp_659 },
    { "InitPalette", 0x2F0F, 0x0F, 0x2F, SIG_VOID, 0, 0 },
    { "EnableMItem", 0x300F, 0x0F, 0x30, SIG_VOID, 1, sig_tp_661 },
    { "DisableMItem", 0x310F, 0x0F, 0x31, SIG_VOID, 1, sig_tp_662 },
    { "CheckMItem", 0x320F, 0x0F, 0x32, SIG_VOID, 2, sig_tp_663 },
    { "SetMItemMark", 0x330F, 0x0F, 0x33, SIG_VOID, 2, sig_tp_664 },
    { "GetMItemMark", 0x340F, 0x0F, 0x34, SIG_W2, 1, sig_tp_665 },
    { "SetMItemStyle", 0x350F, 0x0F, 0x35, SIG_VOID, 2, sig_tp_666 },
    { "GetMItemStyle", 0x360F, 0x0F, 0x36, SIG_REC4, 1, sig_tp_667 },
    { "SetMenuID", 0x370F, 0x0F, 0x37, SIG_VOID, 2, sig_tp_668 },
    { "SetMItemID", 0x380F, 0x0F, 0x38, SIG_VOID, 2, sig_tp_669 },
    { "SetMenuBar", 0x390F, 0x0F, 0x39, SIG_VOID, 1, sig_tp_670 },
    { "SetMItemName", 0x3A0F, 0x0F, 0x3A, SIG_VOID, 2, sig_tp_671 },
    { "GetPopUpDefProc", 0x3B0F, 0x0F, 0x3B, SIG_PTR4, 0, 0 },
    { "PopUpMenuSelect", 0x3C0F, 0x0F, 0x3C, SIG_W2, 5, sig_tp_673 },
    { "NewMenu2", 0x3E0F, 0x0F, 0x3E, SIG_REC4, 2, sig_tp_674 },
    { "InsertMItem2", 0x3F0F, 0x0F, 0x3F, SIG_VOID, 4, sig_tp_675 },
    { "SetMenuTitle2", 0x400F, 0x0F, 0x40, SIG_VOID, 3, sig_tp_676 },
    { "SetMItem2", 0x410F, 0x0F, 0x41, SIG_VOID, 3, sig_tp_677 },
    { "SetMItemName2", 0x420F, 0x0F, 0x42, SIG_VOID, 3, sig_tp_678 },
    { "NewMenuBar2", 0x430F, 0x0F, 0x43, SIG_REC4, 3, sig_tp_679 },
    { "HideMenuBar", 0x450F, 0x0F, 0x45, SIG_VOID, 0, 0 },
    { "ShowMenuBar", 0x460F, 0x0F, 0x46, SIG_VOID, 0, 0 },
    { "SetMItemIcon", 0x470F, 0x0F, 0x47, SIG_VOID, 3, sig_tp_682 },
    { "GetMItemIcon", 0x480F, 0x0F, 0x48, SIG_PTR4, 1, sig_tp_683 },
    { "SetMItemStruct", 0x490F, 0x0F, 0x49, SIG_VOID, 3, sig_tp_684 },
    { "GetMItemStruct", 0x4A0F, 0x0F, 0x4A, SIG_PTR4, 1, sig_tp_685 },
    { "RemoveMItemStruct", 0x4B0F, 0x0F, 0x4B, SIG_VOID, 1, sig_tp_686 },
    { "GetMItemFlag2", 0x4C0F, 0x0F, 0x4C, SIG_W2, 1, sig_tp_687 },
    { "SetMItemFlag2", 0x4D0F, 0x0F, 0x4D, SIG_VOID, 2, sig_tp_688 },
    { "GetMItemBlink", 0x4F0F, 0x0F, 0x4F, SIG_W2, 0, 0 },
    { "InsertPathMItems", 0x500F, 0x0F, 0x50, SIG_VOID, 7, sig_tp_690 },
    { "CtlBootInit", 0x0110, 0x10, 0x01, SIG_VOID, 0, 0 },
    { "CtlStartUp", 0x0210, 0x10, 0x02, SIG_VOID, 2, sig_tp_692 },
    { "CtlShutDown", 0x0310, 0x10, 0x03, SIG_VOID, 0, 0 },
    { "CtlVersion", 0x0410, 0x10, 0x04, SIG_W2, 0, 0 },
    { "CtlReset", 0x0510, 0x10, 0x05, SIG_VOID, 0, 0 },
    { "CtlStatus", 0x0610, 0x10, 0x06, SIG_BOOL2, 0, 0 },
    { "NewControl", 0x0910, 0x10, 0x09, SIG_REC4, 10, sig_tp_697 },
    { "DisposeControl", 0x0A10, 0x10, 0x0A, SIG_VOID, 1, sig_tp_698 },
    { "KillControls", 0x0B10, 0x10, 0x0B, SIG_VOID, 1, sig_tp_699 },
    { "SetCtlTitle", 0x0C10, 0x10, 0x0C, SIG_VOID, 2, sig_tp_700 },
    { "GetCtlTitle", 0x0D10, 0x10, 0x0D, SIG_PTR4, 1, sig_tp_701 },
    { "HideControl", 0x0E10, 0x10, 0x0E, SIG_VOID, 1, sig_tp_702 },
    { "ShowControl", 0x0F10, 0x10, 0x0F, SIG_VOID, 1, sig_tp_703 },
    { "DrawControls", 0x1010, 0x10, 0x10, SIG_VOID, 1, sig_tp_704 },
    { "HiliteControl", 0x1110, 0x10, 0x11, SIG_VOID, 2, sig_tp_705 },
    { "CtlNewRes", 0x1210, 0x10, 0x12, SIG_VOID, 0, 0 },
    { "FindControl", 0x1310, 0x10, 0x13, SIG_W2, 4, sig_tp_707 },
    { "TestControl", 0x1410, 0x10, 0x14, SIG_W2, 3, sig_tp_708 },
    { "TrackControl", 0x1510, 0x10, 0x15, SIG_W2, 4, sig_tp_709 },
    { "MoveControl", 0x1610, 0x10, 0x16, SIG_VOID, 3, sig_tp_710 },
    { "DragControl", 0x1710, 0x10, 0x17, SIG_VOID, 6, sig_tp_711 },
    { "SetCtlIcons", 0x1810, 0x10, 0x18, SIG_REC4, 1, sig_tp_712 },
    { "SetCtlValue", 0x1910, 0x10, 0x19, SIG_VOID, 2, sig_tp_713 },
    { "GetCtlValue", 0x1A10, 0x10, 0x1A, SIG_W2, 1, sig_tp_714 },
    { "SetCtlParams", 0x1B10, 0x10, 0x1B, SIG_VOID, 3, sig_tp_715 },
    { "GetCtlParams", 0x1C10, 0x10, 0x1C, SIG_L4, 1, sig_tp_716 },
    { "DragRect", 0x1D10, 0x10, 0x1D, SIG_REC4, 8, sig_tp_717 },
    { "GrowSize", 0x1E10, 0x10, 0x1E, SIG_L4, 0, 0 },
    { "GetCtlDPage", 0x1F10, 0x10, 0x1F, SIG_W2, 0, 0 },
    { "SetCtlAction", 0x2010, 0x10, 0x20, SIG_VOID, 2, sig_tp_720 },
    { "GetCtlAction", 0x2110, 0x10, 0x21, SIG_PTR4, 1, sig_tp_721 },
    { "SetCtlRefCon", 0x2210, 0x10, 0x22, SIG_VOID, 2, sig_tp_722 },
    { "GetCtlRefCon", 0x2310, 0x10, 0x23, SIG_L4, 1, sig_tp_723 },
    { "EraseControl", 0x2410, 0x10, 0x24, SIG_VOID, 1, sig_tp_724 },
    { "DrawOneCtl", 0x2510, 0x10, 0x25, SIG_VOID, 1, sig_tp_725 },
    { "FindTargetCtl", 0x2610, 0x10, 0x26, SIG_REC4, 0, 0 },
    { "MakeNextCtlTarget", 0x2710, 0x10, 0x27, SIG_REC4, 0, 0 },
    { "MakeThisCtlTarget", 0x2810, 0x10, 0x28, SIG_VOID, 1, sig_tp_728 },
    { "SendEventToCtl", 0x2910, 0x10, 0x29, SIG_BOOL2, 3, sig_tp_729 },
    { "GetCtlID", 0x2A10, 0x10, 0x2A, SIG_L4, 1, sig_tp_730 },
    { "SetCtlID", 0x2B10, 0x10, 0x2B, SIG_VOID, 2, sig_tp_731 },
    { "CallCtlDefProc", 0x2C10, 0x10, 0x2C, SIG_L4, 3, sig_tp_732 },
    { "NotifyControls", 0x2D10, 0x10, 0x2D, SIG_VOID, 4, sig_tp_733 },
    { "NotifyCtls", 0x2D10, 0x10, 0x2D, SIG_VOID, 4, sig_tp_734 },
    { "GetCtlMoreFlags", 0x2E10, 0x10, 0x2E, SIG_W2, 1, sig_tp_735 },
    { "SetCtlMoreFlags", 0x2F10, 0x10, 0x2F, SIG_VOID, 2, sig_tp_736 },
    { "GetCtlHandleFromID", 0x3010, 0x10, 0x30, SIG_REC4, 2, sig_tp_737 },
    { "NewControl2", 0x3110, 0x10, 0x31, SIG_REC4, 3, sig_tp_738 },
    { "CMLoadResource", 0x3210, 0x10, 0x32, SIG_PTR4, 2, sig_tp_739 },
    { "CMReleaseResource", 0x3310, 0x10, 0x33, SIG_VOID, 2, sig_tp_740 },
    { "SetCtlParamPtr", 0x3410, 0x10, 0x34, SIG_VOID, 1, sig_tp_741 },
    { "GetCtlParamPtr", 0x3510, 0x10, 0x35, SIG_PTR4, 0, 0 },
    { "InvalCtls", 0x3710, 0x10, 0x37, SIG_VOID, 1, sig_tp_743 },
    { "FindRadioButton", 0x3910, 0x10, 0x39, SIG_W2, 2, sig_tp_744 },
    { "SetLETextByID", 0x3A10, 0x10, 0x3A, SIG_VOID, 3, sig_tp_745 },
    { "GetLETextByID", 0x3B10, 0x10, 0x3B, SIG_VOID, 3, sig_tp_746 },
    { "SetCtlValueByID", 0x3C10, 0x10, 0x3C, SIG_VOID, 3, sig_tp_747 },
    { "GetCtlValueByID", 0x3D10, 0x10, 0x3D, SIG_W2, 2, sig_tp_748 },
    { "InvalOneCtlByID", 0x3E10, 0x10, 0x3E, SIG_VOID, 2, sig_tp_749 },
    { "HiliteCtlByID", 0x3F10, 0x10, 0x3F, SIG_VOID, 3, sig_tp_750 },
    { "LoaderInitialization", 0x0111, 0x11, 0x01, SIG_VOID, 0, 0 },
    { "LoaderStartUp", 0x0211, 0x11, 0x02, SIG_VOID, 0, 0 },
    { "LoaderShutDown", 0x0311, 0x11, 0x03, SIG_VOID, 0, 0 },
    { "LoaderVersion", 0x0411, 0x11, 0x04, SIG_W2, 0, 0 },
    { "LoaderReset", 0x0511, 0x11, 0x05, SIG_VOID, 0, 0 },
    { "LoaderStatus", 0x0611, 0x11, 0x06, SIG_BOOL2, 0, 0 },
    { "LoadSegNum", 0x0B11, 0x11, 0x0B, SIG_PTR4, 3, sig_tp_757 },
    { "UnloadSegNum", 0x0C11, 0x11, 0x0C, SIG_VOID, 3, sig_tp_758 },
    { "GetLoadSegInfo", 0x0F11, 0x11, 0x0F, SIG_VOID, 4, sig_tp_759 },
    { "GetUserID", 0x1011, 0x11, 0x10, SIG_W2, 1, sig_tp_760 },
    { "LGetPathname", 0x1111, 0x11, 0x11, SIG_PTR4, 2, sig_tp_761 },
    { "UserShutDown", 0x1211, 0x11, 0x12, SIG_W2, 2, sig_tp_762 },
    { "RenamePathname", 0x1311, 0x11, 0x13, SIG_VOID, 2, sig_tp_763 },
    { "GetUserID2", 0x2111, 0x11, 0x21, SIG_W2, 1, sig_tp_764 },
    { "LGetPathname2", 0x2211, 0x11, 0x22, SIG_PTR4, 2, sig_tp_765 },
    { "QDAuxBootInit", 0x0112, 0x12, 0x01, SIG_VOID, 0, 0 },
    { "QDAuxStartUp", 0x0212, 0x12, 0x02, SIG_VOID, 0, 0 },
    { "QDAuxShutDown", 0x0312, 0x12, 0x03, SIG_VOID, 0, 0 },
    { "QDAuxVersion", 0x0412, 0x12, 0x04, SIG_W2, 0, 0 },
    { "QDAuxReset", 0x0512, 0x12, 0x05, SIG_VOID, 0, 0 },
    { "QDAuxStatus", 0x0612, 0x12, 0x06, SIG_BOOL2, 0, 0 },
    { "CopyPixels", 0x0912, 0x12, 0x09, SIG_VOID, 6, sig_tp_772 },
    { "WaitCursor", 0x0A12, 0x12, 0x0A, SIG_VOID, 0, 0 },
    { "DrawIcon", 0x0B12, 0x12, 0x0B, SIG_VOID, 4, sig_tp_774 },
    { "SpecialRect", 0x0C12, 0x12, 0x0C, SIG_VOID, 3, sig_tp_775 },
    { "SeedFill", 0x0D12, 0x12, 0x0D, SIG_VOID, 9, sig_tp_776 },
    { "CalcMask", 0x0E12, 0x12, 0x0E, SIG_VOID, 7, sig_tp_777 },
    { "GetSysIcon", 0x0F12, 0x12, 0x0F, SIG_PTR4, 3, sig_tp_778 },
    { "PixelMap2Rgn", 0x1012, 0x12, 0x10, SIG_REC4, 3, sig_tp_779 },
    { "IBeamCursor", 0x1312, 0x12, 0x13, SIG_VOID, 0, 0 },
    { "WhooshRect", 0x1412, 0x12, 0x14, SIG_VOID, 3, sig_tp_781 },
    { "DrawStringWidth", 0x1512, 0x12, 0x15, SIG_VOID, 3, sig_tp_782 },
    { "UseColorTable", 0x1612, 0x12, 0x16, SIG_PTR4, 3, sig_tp_783 },
    { "RestoreColorTable", 0x1712, 0x12, 0x17, SIG_VOID, 2, sig_tp_784 },
    { "PMBootInit", 0x0113, 0x13, 0x01, SIG_VOID, 0, 0 },
    { "PMStartUp", 0x0213, 0x13, 0x02, SIG_VOID, 2, sig_tp_786 },
    { "PMShutDown", 0x0313, 0x13, 0x03, SIG_VOID, 0, 0 },
    { "PMVersion", 0x0413, 0x13, 0x04, SIG_W2, 0, 0 },
    { "PMReset", 0x0513, 0x13, 0x05, SIG_VOID, 0, 0 },
    { "PMStatus", 0x0613, 0x13, 0x06, SIG_BOOL2, 0, 0 },
    { "PrDefault", 0x0913, 0x13, 0x09, SIG_VOID, 1, sig_tp_791 },
    { "PrValidate", 0x0A13, 0x13, 0x0A, SIG_BOOL2, 1, sig_tp_792 },
    { "PrStlDialog", 0x0B13, 0x13, 0x0B, SIG_BOOL2, 1, sig_tp_793 },
    { "PrJobDialog", 0x0C13, 0x13, 0x0C, SIG_BOOL2, 1, sig_tp_794 },
    { "PrPixelMap", 0x0D13, 0x13, 0x0D, SIG_VOID, 3, sig_tp_795 },
    { "PrOpenDoc", 0x0E13, 0x13, 0x0E, SIG_PTR4, 2, sig_tp_796 },
    { "PrCloseDoc", 0x0F13, 0x13, 0x0F, SIG_VOID, 1, sig_tp_797 },
    { "PrOpenPage", 0x1013, 0x13, 0x10, SIG_VOID, 2, sig_tp_798 },
    { "PrClosePage", 0x1113, 0x13, 0x11, SIG_VOID, 1, sig_tp_799 },
    { "PrPicFile", 0x1213, 0x13, 0x12, SIG_VOID, 3, sig_tp_800 },
    { "PrError", 0x1413, 0x13, 0x14, SIG_W2, 0, 0 },
    { "PrSetError", 0x1513, 0x13, 0x15, SIG_VOID, 1, sig_tp_802 },
    { "PrChoosePrinter", 0x1613, 0x13, 0x16, SIG_BOOL2, 0, 0 },
    { "PrChooser", 0x1613, 0x13, 0x16, SIG_BOOL2, 0, 0 },
    { "PrGetPrinterSpecs", 0x1813, 0x13, 0x18, SIG_L4, 0, 0 },
    { "PrDriverVer", 0x2313, 0x13, 0x23, SIG_W2, 0, 0 },
    { "PrPortVer", 0x2413, 0x13, 0x24, SIG_W2, 0, 0 },
    { "PrGetZoneName", 0x2513, 0x13, 0x25, SIG_PTR4, 0, 0 },
    { "PrGetPrinterDvrName", 0x2813, 0x13, 0x28, SIG_PTR4, 0, 0 },
    { "PrGetPortDvrName", 0x2913, 0x13, 0x29, SIG_PTR4, 0, 0 },
    { "PrGetUserName", 0x2A13, 0x13, 0x2A, SIG_PTR4, 0, 0 },
    { "PrGetNetworkName", 0x2B13, 0x13, 0x2B, SIG_PTR4, 0, 0 },
    { "PMUnloadDriver", 0x3413, 0x13, 0x34, SIG_VOID, 1, sig_tp_813 },
    { "PMLoadDriver", 0x3513, 0x13, 0x35, SIG_VOID, 1, sig_tp_814 },
    { "PrGetDocName", 0x3613, 0x13, 0x36, SIG_PTR4, 0, 0 },
    { "PrSetDocName", 0x3713, 0x13, 0x37, SIG_VOID, 1, sig_tp_816 },
    { "PrGetPgOrientation", 0x3813, 0x13, 0x38, SIG_W2, 1, sig_tp_817 },
    { "LEBootInit", 0x0114, 0x14, 0x01, SIG_VOID, 0, 0 },
    { "LEStartUp", 0x0214, 0x14, 0x02, SIG_VOID, 2, sig_tp_819 },
    { "LEShutDown", 0x0314, 0x14, 0x03, SIG_VOID, 0, 0 },
    { "LEVersion", 0x0414, 0x14, 0x04, SIG_W2, 0, 0 },
    { "LEReset", 0x0514, 0x14, 0x05, SIG_VOID, 0, 0 },
    { "LEStatus", 0x0614, 0x14, 0x06, SIG_BOOL2, 0, 0 },
    { "LENew", 0x0914, 0x14, 0x09, SIG_REC4, 3, sig_tp_824 },
    { "LEDispose", 0x0A14, 0x14, 0x0A, SIG_VOID, 1, sig_tp_825 },
    { "LESetText", 0x0B14, 0x14, 0x0B, SIG_VOID, 3, sig_tp_826 },
    { "LEIdle", 0x0C14, 0x14, 0x0C, SIG_VOID, 1, sig_tp_827 },
    { "LEClick", 0x0D14, 0x14, 0x0D, SIG_VOID, 2, sig_tp_828 },
    { "LESetSelect", 0x0E14, 0x14, 0x0E, SIG_VOID, 3, sig_tp_829 },
    { "LEActivate", 0x0F14, 0x14, 0x0F, SIG_VOID, 1, sig_tp_830 },
    { "LEDeactivate", 0x1014, 0x14, 0x10, SIG_VOID, 1, sig_tp_831 },
    { "LEKey", 0x1114, 0x14, 0x11, SIG_VOID, 3, sig_tp_832 },
    { "LECut", 0x1214, 0x14, 0x12, SIG_VOID, 1, sig_tp_833 },
    { "LECopy", 0x1314, 0x14, 0x13, SIG_VOID, 1, sig_tp_834 },
    { "LEPaste", 0x1414, 0x14, 0x14, SIG_VOID, 1, sig_tp_835 },
    { "LEDelete", 0x1514, 0x14, 0x15, SIG_VOID, 1, sig_tp_836 },
    { "LEInsert", 0x1614, 0x14, 0x16, SIG_VOID, 3, sig_tp_837 },
    { "LEUpdate", 0x1714, 0x14, 0x17, SIG_VOID, 1, sig_tp_838 },
    { "LETextBox", 0x1814, 0x14, 0x18, SIG_VOID, 4, sig_tp_839 },
    { "LEFromScrap", 0x1914, 0x14, 0x19, SIG_VOID, 0, 0 },
    { "LEToScrap", 0x1A14, 0x14, 0x1A, SIG_VOID, 0, 0 },
    { "LEScrapHandle", 0x1B14, 0x14, 0x1B, SIG_PTR4, 0, 0 },
    { "LEGetScrapLen", 0x1C14, 0x14, 0x1C, SIG_W2, 0, 0 },
    { "LESetScrapLen", 0x1D14, 0x14, 0x1D, SIG_VOID, 1, sig_tp_844 },
    { "LESetHilite", 0x1E14, 0x14, 0x1E, SIG_VOID, 2, sig_tp_845 },
    { "LESetCaret", 0x1F14, 0x14, 0x1F, SIG_VOID, 2, sig_tp_846 },
    { "LETextBox2", 0x2014, 0x14, 0x20, SIG_VOID, 4, sig_tp_847 },
    { "LESetJust", 0x2114, 0x14, 0x21, SIG_VOID, 2, sig_tp_848 },
    { "LEGetTextHand", 0x2214, 0x14, 0x22, SIG_PTR4, 1, sig_tp_849 },
    { "LEGetTextLen", 0x2314, 0x14, 0x23, SIG_W2, 1, sig_tp_850 },
    { "GetLEDefProc", 0x2414, 0x14, 0x24, SIG_PTR4, 0, 0 },
    { "LEClassifyKey", 0x2514, 0x14, 0x25, SIG_W2, 1, sig_tp_852 },
    { "DialogBootInit", 0x0115, 0x15, 0x01, SIG_VOID, 0, 0 },
    { "DialogStartUp", 0x0215, 0x15, 0x02, SIG_VOID, 1, sig_tp_854 },
    { "DialogShutDown", 0x0315, 0x15, 0x03, SIG_VOID, 0, 0 },
    { "DialogVersion", 0x0415, 0x15, 0x04, SIG_W2, 0, 0 },
    { "DialogReset", 0x0515, 0x15, 0x05, SIG_VOID, 0, 0 },
    { "DialogStatus", 0x0615, 0x15, 0x06, SIG_BOOL2, 0, 0 },
    { "ErrorSound", 0x0915, 0x15, 0x09, SIG_VOID, 1, sig_tp_859 },
    { "NewModalDialog", 0x0A15, 0x15, 0x0A, SIG_PTR4, 3, sig_tp_860 },
    { "NewModelessDialog", 0x0B15, 0x15, 0x0B, SIG_PTR4, 6, sig_tp_861 },
    { "CloseDialog", 0x0C15, 0x15, 0x0C, SIG_VOID, 1, sig_tp_862 },
    { "NewDItem", 0x0D15, 0x15, 0x0D, SIG_VOID, 8, sig_tp_863 },
    { "RemoveDItem", 0x0E15, 0x15, 0x0E, SIG_VOID, 2, sig_tp_864 },
    { "ModalDialog", 0x0F15, 0x15, 0x0F, SIG_W2, 1, sig_tp_865 },
    { "IsDialogEvent", 0x1015, 0x15, 0x10, SIG_BOOL2, 1, sig_tp_866 },
    { "DialogSelect", 0x1115, 0x15, 0x11, SIG_BOOL2, 3, sig_tp_867 },
    { "DlgCut", 0x1215, 0x15, 0x12, SIG_VOID, 1, sig_tp_868 },
    { "DlgCopy", 0x1315, 0x15, 0x13, SIG_VOID, 1, sig_tp_869 },
    { "DlgPaste", 0x1415, 0x15, 0x14, SIG_VOID, 1, sig_tp_870 },
    { "DlgDelete", 0x1515, 0x15, 0x15, SIG_VOID, 1, sig_tp_871 },
    { "DrawDialog", 0x1615, 0x15, 0x16, SIG_VOID, 1, sig_tp_872 },
    { "Alert", 0x1715, 0x15, 0x17, SIG_W2, 2, sig_tp_873 },
    { "StopAlert", 0x1815, 0x15, 0x18, SIG_W2, 2, sig_tp_874 },
    { "NoteAlert", 0x1915, 0x15, 0x19, SIG_W2, 2, sig_tp_875 },
    { "CautionAlert", 0x1A15, 0x15, 0x1A, SIG_W2, 2, sig_tp_876 },
    { "ParamText", 0x1B15, 0x15, 0x1B, SIG_VOID, 4, sig_tp_877 },
    { "SetDAFont", 0x1C15, 0x15, 0x1C, SIG_VOID, 1, sig_tp_878 },
    { "GetControlDItem", 0x1E15, 0x15, 0x1E, SIG_REC4, 2, sig_tp_879 },
    { "GetIText", 0x1F15, 0x15, 0x1F, SIG_VOID, 3, sig_tp_880 },
    { "SetIText", 0x2015, 0x15, 0x20, SIG_VOID, 3, sig_tp_881 },
    { "SelIText", 0x2115, 0x15, 0x21, SIG_VOID, 4, sig_tp_882 },
    { "SelectIText", 0x2115, 0x15, 0x21, SIG_VOID, 4, sig_tp_883 },
    { "HideDItem", 0x2215, 0x15, 0x22, SIG_VOID, 2, sig_tp_884 },
    { "ShowDItem", 0x2315, 0x15, 0x23, SIG_VOID, 2, sig_tp_885 },
    { "FindDItem", 0x2415, 0x15, 0x24, SIG_W2, 2, sig_tp_886 },
    { "UpdateDialog", 0x2515, 0x15, 0x25, SIG_VOID, 2, sig_tp_887 },
    { "GetDItemType", 0x2615, 0x15, 0x26, SIG_W2, 2, sig_tp_888 },
    { "SetDItemType", 0x2715, 0x15, 0x27, SIG_VOID, 3, sig_tp_889 },
    { "GetDItemBox", 0x2815, 0x15, 0x28, SIG_VOID, 3, sig_tp_890 },
    { "SetDItemBox", 0x2915, 0x15, 0x29, SIG_VOID, 3, sig_tp_891 },
    { "GetFirstDItem", 0x2A15, 0x15, 0x2A, SIG_W2, 1, sig_tp_892 },
    { "GetNextDItem", 0x2B15, 0x15, 0x2B, SIG_W2, 2, sig_tp_893 },
    { "ModalDialog2", 0x2C15, 0x15, 0x2C, SIG_L4, 1, sig_tp_894 },
    { "GetDItemValue", 0x2E15, 0x15, 0x2E, SIG_W2, 2, sig_tp_895 },
    { "SetDItemValue", 0x2F15, 0x15, 0x2F, SIG_VOID, 3, sig_tp_896 },
    { "GetNewModalDialog", 0x3215, 0x15, 0x32, SIG_PTR4, 1, sig_tp_897 },
    { "GetNewDItem", 0x3315, 0x15, 0x33, SIG_VOID, 2, sig_tp_898 },
    { "GetAlertStage", 0x3415, 0x15, 0x34, SIG_W2, 0, 0 },
    { "ResetAlertStage", 0x3515, 0x15, 0x35, SIG_VOID, 0, 0 },
    { "DefaultFilter", 0x3615, 0x15, 0x36, SIG_BOOL2, 3, sig_tp_901 },
    { "GetDefButton", 0x3715, 0x15, 0x37, SIG_W2, 1, sig_tp_902 },
    { "SetDefButton", 0x3815, 0x15, 0x38, SIG_VOID, 2, sig_tp_903 },
    { "DisableDItem", 0x3915, 0x15, 0x39, SIG_VOID, 2, sig_tp_904 },
    { "EnableDItem", 0x3A15, 0x15, 0x3A, SIG_VOID, 2, sig_tp_905 },
    { "ScrapBootInit", 0x0116, 0x16, 0x01, SIG_VOID, 0, 0 },
    { "ScrapStartUp", 0x0216, 0x16, 0x02, SIG_VOID, 0, 0 },
    { "ScrapShutDown", 0x0316, 0x16, 0x03, SIG_VOID, 0, 0 },
    { "ScrapVersion", 0x0416, 0x16, 0x04, SIG_W2, 0, 0 },
    { "ScrapReset", 0x0516, 0x16, 0x05, SIG_VOID, 0, 0 },
    { "ScrapStatus", 0x0616, 0x16, 0x06, SIG_BOOL2, 0, 0 },
    { "UnloadScrap", 0x0916, 0x16, 0x09, SIG_VOID, 0, 0 },
    { "LoadScrap", 0x0A16, 0x16, 0x0A, SIG_VOID, 0, 0 },
    { "ZeroScrap", 0x0B16, 0x16, 0x0B, SIG_VOID, 0, 0 },
    { "PutScrap", 0x0C16, 0x16, 0x0C, SIG_VOID, 3, sig_tp_915 },
    { "GetScrap", 0x0D16, 0x16, 0x0D, SIG_VOID, 2, sig_tp_916 },
    { "GetScrapHandle", 0x0E16, 0x16, 0x0E, SIG_REC4, 1, sig_tp_917 },
    { "GetScrapSize", 0x0F16, 0x16, 0x0F, SIG_L4, 1, sig_tp_918 },
    { "GetScrapPath", 0x1016, 0x16, 0x10, SIG_PTR4, 0, 0 },
    { "SetScrapPath", 0x1116, 0x16, 0x11, SIG_VOID, 1, sig_tp_920 },
    { "GetScrapCount", 0x1216, 0x16, 0x12, SIG_W2, 0, 0 },
    { "GetScrapState", 0x1316, 0x16, 0x13, SIG_W2, 0, 0 },
    { "GetIndScrap", 0x1416, 0x16, 0x14, SIG_VOID, 2, sig_tp_923 },
    { "ShowClipboard", 0x1516, 0x16, 0x15, SIG_PTR4, 2, sig_tp_924 },
    { "SFBootInit", 0x0117, 0x17, 0x01, SIG_VOID, 0, 0 },
    { "SFStartUp", 0x0217, 0x17, 0x02, SIG_VOID, 2, sig_tp_926 },
    { "SFShutDown", 0x0317, 0x17, 0x03, SIG_VOID, 0, 0 },
    { "SFVersion", 0x0417, 0x17, 0x04, SIG_W2, 0, 0 },
    { "SFReset", 0x0517, 0x17, 0x05, SIG_VOID, 0, 0 },
    { "SFStatus", 0x0617, 0x17, 0x06, SIG_BOOL2, 0, 0 },
    { "SFGetFile", 0x0917, 0x17, 0x09, SIG_VOID, 6, sig_tp_931 },
    { "SFPutFile", 0x0A17, 0x17, 0x0A, SIG_VOID, 6, sig_tp_932 },
    { "SFPGetFile", 0x0B17, 0x17, 0x0B, SIG_VOID, 8, sig_tp_933 },
    { "SFPPutFile", 0x0C17, 0x17, 0x0C, SIG_VOID, 8, sig_tp_934 },
    { "SFAllCaps", 0x0D17, 0x17, 0x0D, SIG_VOID, 1, sig_tp_935 },
    { "SFGetFile2", 0x0E17, 0x17, 0x0E, SIG_VOID, 7, sig_tp_936 },
    { "SFPutFile2", 0x0F17, 0x17, 0x0F, SIG_VOID, 7, sig_tp_937 },
    { "SFPGetFile2", 0x1017, 0x17, 0x10, SIG_VOID, 10, sig_tp_938 },
    { "SFPPutFile2", 0x1117, 0x17, 0x11, SIG_VOID, 10, sig_tp_939 },
    { "SFShowInvisible", 0x1217, 0x17, 0x12, SIG_BOOL2, 1, sig_tp_940 },
    { "SFReScan", 0x1317, 0x17, 0x13, SIG_VOID, 2, sig_tp_941 },
    { "SFMultiGet2", 0x1417, 0x17, 0x14, SIG_VOID, 7, sig_tp_942 },
    { "SFPMultiGet2", 0x1517, 0x17, 0x15, SIG_VOID, 10, sig_tp_943 },
    { "NSBootInit", 0x0119, 0x19, 0x01, SIG_VOID, 0, 0 },
    { "NSStartUp", 0x0219, 0x19, 0x02, SIG_VOID, 2, sig_tp_945 },
    { "NSShutDown", 0x0319, 0x19, 0x03, SIG_VOID, 0, 0 },
    { "NSVersion", 0x0419, 0x19, 0x04, SIG_W2, 0, 0 },
    { "NSReset", 0x0519, 0x19, 0x05, SIG_VOID, 0, 0 },
    { "NSStatus", 0x0619, 0x19, 0x06, SIG_BOOL2, 0, 0 },
    { "AllocGen", 0x0919, 0x19, 0x09, SIG_W2, 1, sig_tp_950 },
    { "DeallocGen", 0x0A19, 0x19, 0x0A, SIG_VOID, 1, sig_tp_951 },
    { "NoteOn", 0x0B19, 0x19, 0x0B, SIG_VOID, 4, sig_tp_952 },
    { "NoteOff", 0x0C19, 0x19, 0x0C, SIG_VOID, 2, sig_tp_953 },
    { "AllNotesOff", 0x0D19, 0x19, 0x0D, SIG_VOID, 0, 0 },
    { "NSSetUpdateRate", 0x0E19, 0x19, 0x0E, SIG_W2, 1, sig_tp_955 },
    { "NSSetUserUpdateRtn", 0x0F19, 0x19, 0x0F, SIG_PTR4, 1, sig_tp_956 },
    { "SeqBootInit", 0x011A, 0x1A, 0x01, SIG_VOID, 0, 0 },
    { "SeqStartUp", 0x021A, 0x1A, 0x02, SIG_VOID, 4, sig_tp_958 },
    { "SeqShutDown", 0x031A, 0x1A, 0x03, SIG_VOID, 0, 0 },
    { "SeqVersion", 0x041A, 0x1A, 0x04, SIG_W2, 0, 0 },
    { "SeqReset", 0x051A, 0x1A, 0x05, SIG_VOID, 0, 0 },
    { "SeqStatus", 0x061A, 0x1A, 0x06, SIG_BOOL2, 0, 0 },
    { "SetIncr", 0x091A, 0x1A, 0x09, SIG_VOID, 1, sig_tp_963 },
    { "ClearIncr", 0x0A1A, 0x1A, 0x0A, SIG_W2, 0, 0 },
    { "GetTimer", 0x0B1A, 0x1A, 0x0B, SIG_W2, 0, 0 },
    { "SeqAllNotesOff", 0x0D1A, 0x1A, 0x0D, SIG_VOID, 0, 0 },
    { "SetTrkInfo", 0x0E1A, 0x1A, 0x0E, SIG_VOID, 3, sig_tp_967 },
    { "StartSeq", 0x0F1A, 0x1A, 0x0F, SIG_VOID, 3, sig_tp_968 },
    { "StepSeq", 0x101A, 0x1A, 0x10, SIG_VOID, 0, 0 },
    { "StopSeq", 0x111A, 0x1A, 0x11, SIG_VOID, 1, sig_tp_970 },
    { "SetInstTable", 0x121A, 0x1A, 0x12, SIG_VOID, 1, sig_tp_971 },
    { "StartInts", 0x131A, 0x1A, 0x13, SIG_VOID, 0, 0 },
    { "StopInts", 0x141A, 0x1A, 0x14, SIG_VOID, 0, 0 },
    { "StartSeqRel", 0x151A, 0x1A, 0x15, SIG_VOID, 3, sig_tp_974 },
    { "FMBootInit", 0x011B, 0x1B, 0x01, SIG_VOID, 0, 0 },
    { "FMStartUp", 0x021B, 0x1B, 0x02, SIG_VOID, 2, sig_tp_976 },
    { "FMShutDown", 0x031B, 0x1B, 0x03, SIG_VOID, 0, 0 },
    { "FMVersion", 0x041B, 0x1B, 0x04, SIG_W2, 0, 0 },
    { "FMReset", 0x051B, 0x1B, 0x05, SIG_VOID, 0, 0 },
    { "FMStatus", 0x061B, 0x1B, 0x06, SIG_BOOL2, 0, 0 },
    { "CountFamilies", 0x091B, 0x1B, 0x09, SIG_W2, 1, sig_tp_981 },
    { "FindFamily", 0x0A1B, 0x1B, 0x0A, SIG_W2, 3, sig_tp_982 },
    { "GetFamInfo", 0x0B1B, 0x1B, 0x0B, SIG_W2, 2, sig_tp_983 },
    { "GetFamNum", 0x0C1B, 0x1B, 0x0C, SIG_W2, 1, sig_tp_984 },
    { "AddFamily", 0x0D1B, 0x1B, 0x0D, SIG_VOID, 2, sig_tp_985 },
    { "InstallFont", 0x0E1B, 0x1B, 0x0E, SIG_VOID, 2, sig_tp_986 },
    { "SetPurgeStat", 0x0F1B, 0x1B, 0x0F, SIG_VOID, 2, sig_tp_987 },
    { "CountFonts", 0x101B, 0x1B, 0x10, SIG_W2, 2, sig_tp_988 },
    { "FindFontStats", 0x111B, 0x1B, 0x11, SIG_VOID, 4, sig_tp_989 },
    { "LoadFont", 0x121B, 0x1B, 0x12, SIG_VOID, 4, sig_tp_990 },
    { "LoadSysFont", 0x131B, 0x1B, 0x13, SIG_VOID, 0, 0 },
    { "AddFontVar", 0x141B, 0x1B, 0x14, SIG_VOID, 2, sig_tp_992 },
    { "FixFontMenu", 0x151B, 0x1B, 0x15, SIG_VOID, 3, sig_tp_993 },
    { "ChooseFont", 0x161B, 0x1B, 0x16, SIG_L4, 2, sig_tp_994 },
    { "ItemID2FamNum", 0x171B, 0x1B, 0x17, SIG_W2, 1, sig_tp_995 },
    { "FMSetSysFont", 0x181B, 0x1B, 0x18, SIG_VOID, 1, sig_tp_996 },
    { "FMGetSysFID", 0x191B, 0x1B, 0x19, SIG_L4, 0, 0 },
    { "FMGetCurFID", 0x1A1B, 0x1B, 0x1A, SIG_L4, 0, 0 },
    { "FamNum2ItemID", 0x1B1B, 0x1B, 0x1B, SIG_W2, 1, sig_tp_999 },
    { "InstallWithStats", 0x1C1B, 0x1B, 0x1C, SIG_VOID, 3, sig_tp_1000 },
    { "ListBootInit", 0x011C, 0x1C, 0x01, SIG_VOID, 0, 0 },
    { "ListStartUp", 0x021C, 0x1C, 0x02, SIG_VOID, 0, 0 },
    { "ListShutDown", 0x031C, 0x1C, 0x03, SIG_VOID, 0, 0 },
    { "ListVersion", 0x041C, 0x1C, 0x04, SIG_W2, 0, 0 },
    { "ListReset", 0x051C, 0x1C, 0x05, SIG_VOID, 0, 0 },
    { "ListStatus", 0x061C, 0x1C, 0x06, SIG_BOOL2, 0, 0 },
    { "CreateList", 0x091C, 0x1C, 0x09, SIG_REC4, 2, sig_tp_1007 },
    { "SortList", 0x0A1C, 0x1C, 0x0A, SIG_VOID, 2, sig_tp_1008 },
    { "NextMember", 0x0B1C, 0x1C, 0x0B, SIG_PTR4, 2, sig_tp_1009 },
    { "DrawMember", 0x0C1C, 0x1C, 0x0C, SIG_VOID, 2, sig_tp_1010 },
    { "SelectMember", 0x0D1C, 0x1C, 0x0D, SIG_VOID, 2, sig_tp_1011 },
    { "GetListDefProc", 0x0E1C, 0x1C, 0x0E, SIG_PTR4, 0, 0 },
    { "ResetMember", 0x0F1C, 0x1C, 0x0F, SIG_PTR4, 1, sig_tp_1013 },
    { "NewList", 0x101C, 0x1C, 0x10, SIG_VOID, 2, sig_tp_1014 },
    { "DrawMember2", 0x111C, 0x1C, 0x11, SIG_VOID, 2, sig_tp_1015 },
    { "NextMember2", 0x121C, 0x1C, 0x12, SIG_W2, 2, sig_tp_1016 },
    { "ResetMember2", 0x131C, 0x1C, 0x13, SIG_W2, 1, sig_tp_1017 },
    { "SelectMember2", 0x141C, 0x1C, 0x14, SIG_VOID, 2, sig_tp_1018 },
    { "SortList2", 0x151C, 0x1C, 0x15, SIG_VOID, 2, sig_tp_1019 },
    { "NewList2", 0x161C, 0x1C, 0x16, SIG_VOID, 6, sig_tp_1020 },
    { "ListKey", 0x171C, 0x1C, 0x17, SIG_VOID, 3, sig_tp_1021 },
    { "CompareStrings", 0x181C, 0x1C, 0x18, SIG_W2, 3, sig_tp_1022 },
    { "ACEBootInit", 0x011D, 0x1D, 0x01, SIG_VOID, 0, 0 },
    { "ACEStartUp", 0x021D, 0x1D, 0x02, SIG_VOID, 1, sig_tp_1024 },
    { "ACEShutDown", 0x031D, 0x1D, 0x03, SIG_VOID, 0, 0 },
    { "ACEVersion", 0x041D, 0x1D, 0x04, SIG_W2, 0, 0 },
    { "ACEReset", 0x051D, 0x1D, 0x05, SIG_VOID, 0, 0 },
    { "ACEStatus", 0x061D, 0x1D, 0x06, SIG_BOOL2, 0, 0 },
    { "ACEInfo", 0x071D, 0x1D, 0x07, SIG_L4, 1, sig_tp_1029 },
    { "ACECompress", 0x091D, 0x1D, 0x09, SIG_VOID, 6, sig_tp_1030 },
    { "ACEExpand", 0x0A1D, 0x1D, 0x0A, SIG_VOID, 6, sig_tp_1031 },
    { "ACECompBegin", 0x0B1D, 0x1D, 0x0B, SIG_VOID, 0, 0 },
    { "ACEExpBegin", 0x0C1D, 0x1D, 0x0C, SIG_VOID, 0, 0 },
    { "GetACEExpState", 0x0D1D, 0x1D, 0x0D, SIG_VOID, 1, sig_tp_1034 },
    { "SetACEExpState", 0x0E1D, 0x1D, 0x0E, SIG_VOID, 1, sig_tp_1035 },
    { "ResourceBootInit", 0x011E, 0x1E, 0x01, SIG_VOID, 0, 0 },
    { "ResourceStartUp", 0x021E, 0x1E, 0x02, SIG_VOID, 1, sig_tp_1037 },
    { "ResourceShutDown", 0x031E, 0x1E, 0x03, SIG_VOID, 0, 0 },
    { "ResourceVersion", 0x041E, 0x1E, 0x04, SIG_W2, 0, 0 },
    { "ResourceReset", 0x051E, 0x1E, 0x05, SIG_VOID, 0, 0 },
    { "ResourceStatus", 0x061E, 0x1E, 0x06, SIG_BOOL2, 0, 0 },
    { "CreateResourceFile", 0x091E, 0x1E, 0x09, SIG_VOID, 4, sig_tp_1042 },
    { "OpenResourceFile", 0x0A1E, 0x1E, 0x0A, SIG_W2, 3, sig_tp_1043 },
    { "CloseResourceFile", 0x0B1E, 0x1E, 0x0B, SIG_VOID, 1, sig_tp_1044 },
    { "AddResource", 0x0C1E, 0x1E, 0x0C, SIG_VOID, 4, sig_tp_1045 },
    { "UpdateResourceFile", 0x0D1E, 0x1E, 0x0D, SIG_VOID, 1, sig_tp_1046 },
    { "LoadResource", 0x0E1E, 0x1E, 0x0E, SIG_PTR4, 2, sig_tp_1047 },
    { "RemoveResource", 0x0F1E, 0x1E, 0x0F, SIG_VOID, 2, sig_tp_1048 },
    { "MarkResourceChange", 0x101E, 0x1E, 0x10, SIG_VOID, 3, sig_tp_1049 },
    { "SetCurResourceFile", 0x111E, 0x1E, 0x11, SIG_VOID, 1, sig_tp_1050 },
    { "GetCurResourceFile", 0x121E, 0x1E, 0x12, SIG_W2, 0, 0 },
    { "SetCurResourceApp", 0x131E, 0x1E, 0x13, SIG_VOID, 1, sig_tp_1052 },
    { "GetCurResourceApp", 0x141E, 0x1E, 0x14, SIG_W2, 0, 0 },
    { "HomeResourceFile", 0x151E, 0x1E, 0x15, SIG_W2, 2, sig_tp_1054 },
    { "WriteResource", 0x161E, 0x1E, 0x16, SIG_VOID, 2, sig_tp_1055 },
    { "ReleaseResource", 0x171E, 0x1E, 0x17, SIG_VOID, 3, sig_tp_1056 },
    { "DetachResource", 0x181E, 0x1E, 0x18, SIG_VOID, 2, sig_tp_1057 },
    { "UniqueResourceID", 0x191E, 0x1E, 0x19, SIG_REC4, 2, sig_tp_1058 },
    { "SetResourceID", 0x1A1E, 0x1E, 0x1A, SIG_VOID, 3, sig_tp_1059 },
    { "GetResourceAttr", 0x1B1E, 0x1E, 0x1B, SIG_REC4, 2, sig_tp_1060 },
    { "SetResourceAttr", 0x1C1E, 0x1E, 0x1C, SIG_VOID, 3, sig_tp_1061 },
    { "GetResourceSize", 0x1D1E, 0x1E, 0x1D, SIG_L4, 2, sig_tp_1062 },
    { "MatchResourceHandle", 0x1E1E, 0x1E, 0x1E, SIG_VOID, 2, sig_tp_1063 },
    { "GetOpenFileRefNum", 0x1F1E, 0x1E, 0x1F, SIG_W2, 1, sig_tp_1064 },
    { "CountTypes", 0x201E, 0x1E, 0x20, SIG_W2, 0, 0 },
    { "GetIndType", 0x211E, 0x1E, 0x21, SIG_REC4, 1, sig_tp_1066 },
    { "CountResources", 0x221E, 0x1E, 0x22, SIG_L4, 1, sig_tp_1067 },
    { "GetIndResource", 0x231E, 0x1E, 0x23, SIG_REC4, 2, sig_tp_1068 },
    { "SetResourceLoad", 0x241E, 0x1E, 0x24, SIG_W2, 1, sig_tp_1069 },
    { "SetResourceFileDepth", 0x251E, 0x1E, 0x25, SIG_W2, 1, sig_tp_1070 },
    { "GetMapHandle", 0x261E, 0x1E, 0x26, SIG_REC4, 1, sig_tp_1071 },
    { "LoadAbsResource", 0x271E, 0x1E, 0x27, SIG_L4, 4, sig_tp_1072 },
    { "ResourceConverter", 0x281E, 0x1E, 0x28, SIG_VOID, 3, sig_tp_1073 },
    { "LoadResource2", 0x291E, 0x1E, 0x29, SIG_PTR4, 4, sig_tp_1074 },
    { "RMFindNamedResource", 0x2A1E, 0x1E, 0x2A, SIG_L4, 3, sig_tp_1075 },
    { "RMGetResourceName", 0x2B1E, 0x1E, 0x2B, SIG_VOID, 3, sig_tp_1076 },
    { "RMLoadNamedResource", 0x2C1E, 0x1E, 0x2C, SIG_PTR4, 2, sig_tp_1077 },
    { "RMSetResourceName", 0x2D1E, 0x1E, 0x2D, SIG_VOID, 3, sig_tp_1078 },
    { "OpenResourceFileByID", 0x2E1E, 0x1E, 0x2E, SIG_W2, 2, sig_tp_1079 },
    { "CompactResourceFile", 0x2F1E, 0x1E, 0x2F, SIG_VOID, 2, sig_tp_1080 },
    { "MidiBootInit", 0x0120, 0x20, 0x01, SIG_VOID, 0, 0 },
    { "MidiStartUp", 0x0220, 0x20, 0x02, SIG_VOID, 2, sig_tp_1082 },
    { "MidiShutDown", 0x0320, 0x20, 0x03, SIG_VOID, 0, 0 },
    { "MidiVersion", 0x0420, 0x20, 0x04, SIG_W2, 0, 0 },
    { "MidiReset", 0x0520, 0x20, 0x05, SIG_VOID, 0, 0 },
    { "MidiStatus", 0x0620, 0x20, 0x06, SIG_BOOL2, 0, 0 },
    { "MidiControl", 0x0920, 0x20, 0x09, SIG_VOID, 2, sig_tp_1087 },
    { "MidiDevice", 0x0A20, 0x20, 0x0A, SIG_VOID, 2, sig_tp_1088 },
    { "MidiClock", 0x0B20, 0x20, 0x0B, SIG_VOID, 2, sig_tp_1089 },
    { "MidiInfo", 0x0C20, 0x20, 0x0C, SIG_L4, 1, sig_tp_1090 },
    { "MidiReadPacket", 0x0D20, 0x20, 0x0D, SIG_W2, 2, sig_tp_1091 },
    { "MidiWritePacket", 0x0E20, 0x20, 0x0E, SIG_W2, 1, sig_tp_1092 },
    { "VDBootInit", 0x0121, 0x21, 0x01, SIG_VOID, 0, 0 },
    { "VDStartUp", 0x0221, 0x21, 0x02, SIG_VOID, 0, 0 },
    { "VDShutDown", 0x0321, 0x21, 0x03, SIG_VOID, 0, 0 },
    { "VDVersion", 0x0421, 0x21, 0x04, SIG_W2, 0, 0 },
    { "VDReset", 0x0521, 0x21, 0x05, SIG_VOID, 0, 0 },
    { "VDStatus", 0x0621, 0x21, 0x06, SIG_BOOL2, 0, 0 },
    { "VDInStatus", 0x0921, 0x21, 0x09, SIG_W2, 1, sig_tp_1099 },
    { "VDInSetStd", 0x0A21, 0x21, 0x0A, SIG_VOID, 1, sig_tp_1100 },
    { "VDInGetStd", 0x0B21, 0x21, 0x0B, SIG_W2, 0, 0 },
    { "VDInConvAdj", 0x0C21, 0x21, 0x0C, SIG_VOID, 2, sig_tp_1102 },
    { "VDKeyControl", 0x0D21, 0x21, 0x0D, SIG_VOID, 2, sig_tp_1103 },
    { "VDKeyStatus", 0x0E21, 0x21, 0x0E, SIG_W2, 1, sig_tp_1104 },
    { "VDKeySetKCol", 0x0F21, 0x21, 0x0F, SIG_VOID, 3, sig_tp_1105 },
    { "VDKeyGetKRCol", 0x1021, 0x21, 0x10, SIG_W2, 0, 0 },
    { "VDKeyGetKGCol", 0x1121, 0x21, 0x11, SIG_W2, 0, 0 },
    { "VDKeyGetKBCol", 0x1221, 0x21, 0x12, SIG_W2, 0, 0 },
    { "VDKeySetKDiss", 0x1321, 0x21, 0x13, SIG_VOID, 1, sig_tp_1109 },
    { "VDKeyGetKDiss", 0x1421, 0x21, 0x14, SIG_W2, 0, 0 },
    { "VDKeySetNKDiss", 0x1521, 0x21, 0x15, SIG_VOID, 1, sig_tp_1111 },
    { "VDKeyGetNKDiss", 0x1621, 0x21, 0x16, SIG_W2, 0, 0 },
    { "VDOutSetStd", 0x1721, 0x21, 0x17, SIG_VOID, 1, sig_tp_1113 },
    { "VDOutGetStd", 0x1821, 0x21, 0x18, SIG_W2, 0, 0 },
    { "VDOutControl", 0x1921, 0x21, 0x19, SIG_VOID, 2, sig_tp_1115 },
    { "VDOutStatus", 0x1A21, 0x21, 0x1A, SIG_W2, 1, sig_tp_1116 },
    { "VDGetFeatures", 0x1B21, 0x21, 0x1B, SIG_W2, 1, sig_tp_1117 },
    { "VDInControl", 0x1C21, 0x21, 0x1C, SIG_VOID, 2, sig_tp_1118 },
    { "VDGGControl", 0x1D21, 0x21, 0x1D, SIG_VOID, 2, sig_tp_1119 },
    { "VDGGStatus", 0x1E21, 0x21, 0x1E, SIG_W2, 1, sig_tp_1120 },
    { "TEBootInit", 0x0122, 0x22, 0x01, SIG_VOID, 0, 0 },
    { "TEStartUp", 0x0222, 0x22, 0x02, SIG_VOID, 2, sig_tp_1122 },
    { "TEShutDown", 0x0322, 0x22, 0x03, SIG_VOID, 0, 0 },
    { "TEVersion", 0x0422, 0x22, 0x04, SIG_W2, 0, 0 },
    { "TEReset", 0x0522, 0x22, 0x05, SIG_VOID, 0, 0 },
    { "TEStatus", 0x0622, 0x22, 0x06, SIG_W2, 0, 0 },
    { "TENew", 0x0922, 0x22, 0x09, SIG_REC4, 1, sig_tp_1127 },
    { "TEKill", 0x0A22, 0x22, 0x0A, SIG_VOID, 1, sig_tp_1128 },
    { "TESetText", 0x0B22, 0x22, 0x0B, SIG_VOID, 6, sig_tp_1129 },
    { "TEGetText", 0x0C22, 0x22, 0x0C, SIG_L4, 6, sig_tp_1130 },
    { "TEGetTextInfo", 0x0D22, 0x22, 0x0D, SIG_VOID, 3, sig_tp_1131 },
    { "TEIdle", 0x0E22, 0x22, 0x0E, SIG_VOID, 1, sig_tp_1132 },
    { "TEActivate", 0x0F22, 0x22, 0x0F, SIG_VOID, 1, sig_tp_1133 },
    { "TEDeactivate", 0x1022, 0x22, 0x10, SIG_VOID, 1, sig_tp_1134 },
    { "TEClick", 0x1122, 0x22, 0x11, SIG_VOID, 2, sig_tp_1135 },
    { "TEUpdate", 0x1222, 0x22, 0x12, SIG_VOID, 1, sig_tp_1136 },
    { "TEPaintText", 0x1322, 0x22, 0x13, SIG_L4, 5, sig_tp_1137 },
    { "TEKey", 0x1422, 0x22, 0x14, SIG_VOID, 2, sig_tp_1138 },
    { "TECut", 0x1622, 0x22, 0x16, SIG_VOID, 1, sig_tp_1139 },
    { "TECopy", 0x1722, 0x22, 0x17, SIG_VOID, 1, sig_tp_1140 },
    { "TEPaste", 0x1822, 0x22, 0x18, SIG_VOID, 1, sig_tp_1141 },
    { "TEClear", 0x1922, 0x22, 0x19, SIG_VOID, 1, sig_tp_1142 },
    { "TEInsert", 0x1A22, 0x22, 0x1A, SIG_VOID, 6, sig_tp_1143 },
    { "TEReplace", 0x1B22, 0x22, 0x1B, SIG_VOID, 6, sig_tp_1144 },
    { "TEGetSelection", 0x1C22, 0x22, 0x1C, SIG_VOID, 3, sig_tp_1145 },
    { "TESetSelection", 0x1D22, 0x22, 0x1D, SIG_VOID, 3, sig_tp_1146 },
    { "TEGetSelectionStyle", 0x1E22, 0x22, 0x1E, SIG_W2, 3, sig_tp_1147 },
    { "TEStyleChange", 0x1F22, 0x22, 0x1F, SIG_VOID, 3, sig_tp_1148 },
    { "TEOffsetToPoint", 0x2022, 0x22, 0x20, SIG_VOID, 4, sig_tp_1149 },
    { "TEPointToOffset", 0x2122, 0x22, 0x21, SIG_L4, 3, sig_tp_1150 },
    { "TEGetDefProc", 0x2222, 0x22, 0x22, SIG_PTR4, 0, 0 },
    { "TEGetRuler", 0x2322, 0x22, 0x23, SIG_VOID, 3, sig_tp_1152 },
    { "TESetRuler", 0x2422, 0x22, 0x24, SIG_VOID, 3, sig_tp_1153 },
    { "TEScroll", 0x2522, 0x22, 0x25, SIG_VOID, 4, sig_tp_1154 },
    { "TEGetInternalProc", 0x2622, 0x22, 0x26, SIG_PTR4, 0, 0 },
    { "TEGetLastError", 0x2722, 0x22, 0x27, SIG_W2, 2, sig_tp_1156 },
    { "TECompactRecord", 0x2822, 0x22, 0x28, SIG_VOID, 1, sig_tp_1157 },
    { "MSBootInit", 0x0123, 0x23, 0x01, SIG_VOID, 0, 0 },
    { "MSStartUp", 0x0223, 0x23, 0x02, SIG_VOID, 0, 0 },
    { "MSShutDown", 0x0323, 0x23, 0x03, SIG_VOID, 0, 0 },
    { "MSVersion", 0x0423, 0x23, 0x04, SIG_REC4, 0, 0 },
    { "MSReset", 0x0523, 0x23, 0x05, SIG_VOID, 0, 0 },
    { "MSStatus", 0x0623, 0x23, 0x06, SIG_REC4, 0, 0 },
    { "SetBasicChan", 0x0923, 0x23, 0x09, SIG_VOID, 1, sig_tp_1164 },
    { "SetBasicChannel", 0x0923, 0x23, 0x09, SIG_VOID, 1, sig_tp_1165 },
    { "SetMIDIMode", 0x0A23, 0x23, 0x0A, SIG_VOID, 1, sig_tp_1166 },
    { "PlayNote", 0x0B23, 0x23, 0x0B, SIG_VOID, 3, sig_tp_1167 },
    { "StopNote", 0x0C23, 0x23, 0x0C, SIG_VOID, 2, sig_tp_1168 },
    { "KillAllNotes", 0x0D23, 0x23, 0x0D, SIG_VOID, 0, 0 },
    { "SetRecTrack", 0x0E23, 0x23, 0x0E, SIG_VOID, 1, sig_tp_1170 },
    { "SetPlayTrack", 0x0F23, 0x23, 0x0F, SIG_VOID, 2, sig_tp_1171 },
    { "TrackToChannel", 0x1023, 0x23, 0x10, SIG_VOID, 2, sig_tp_1172 },
    { "Locate", 0x1123, 0x23, 0x11, SIG_PTR4, 2, sig_tp_1173 },
    { "SetVelComp", 0x1223, 0x23, 0x12, SIG_VOID, 1, sig_tp_1174 },
    { "SetMIDIPort", 0x1323, 0x23, 0x13, SIG_VOID, 2, sig_tp_1175 },
    { "SetInstrument", 0x1423, 0x23, 0x14, SIG_VOID, 2, sig_tp_1176 },
    { "SeqPlayer", 0x1523, 0x23, 0x15, SIG_VOID, 1, sig_tp_1177 },
    { "SetTempo", 0x1623, 0x23, 0x16, SIG_VOID, 1, sig_tp_1178 },
    { "SetCallBack", 0x1723, 0x23, 0x17, SIG_VOID, 1, sig_tp_1179 },
    { "SysExOut", 0x1823, 0x23, 0x18, SIG_VOID, 3, sig_tp_1180 },
    { "SetBeat", 0x1923, 0x23, 0x19, SIG_VOID, 1, sig_tp_1181 },
    { "MIDIMessage", 0x1A23, 0x23, 0x1A, SIG_VOID, 5, sig_tp_1182 },
    { "LocateEnd", 0x1B23, 0x23, 0x1B, SIG_REC4, 1, sig_tp_1183 },
    { "Merge", 0x1C23, 0x23, 0x1C, SIG_VOID, 2, sig_tp_1184 },
    { "DeleteTrack", 0x1D23, 0x23, 0x1D, SIG_VOID, 2, sig_tp_1185 },
    { "SetMetro", 0x1E23, 0x23, 0x1E, SIG_VOID, 3, sig_tp_1186 },
    { "ConvertToTime", 0x2023, 0x23, 0x20, SIG_L4, 4, sig_tp_1187 },
    { "MSSuspend", 0x2223, 0x23, 0x22, SIG_VOID, 0, 0 },
    { "MSResume", 0x2323, 0x23, 0x23, SIG_VOID, 0, 0 },
    { "SetTuningTable", 0x2423, 0x23, 0x24, SIG_VOID, 1, sig_tp_1190 },
    { "GetTuningTable", 0x2523, 0x23, 0x25, SIG_VOID, 1, sig_tp_1191 },
    { "SetTrackOut", 0x2623, 0x23, 0x26, SIG_VOID, 2, sig_tp_1192 },
    { "InitMIDIDriver", 0x2723, 0x23, 0x27, SIG_VOID, 4, sig_tp_1193 },
    { "RemoveMIDIDriver", 0x2823, 0x23, 0x28, SIG_VOID, 0, 0 },
    { "MCBootInit", 0x0126, 0x26, 0x01, SIG_VOID, 0, 0 },
    { "MCStartUp", 0x0226, 0x26, 0x02, SIG_VOID, 1, sig_tp_1196 },
    { "MCShutDown", 0x0326, 0x26, 0x03, SIG_VOID, 0, 0 },
    { "MCVersion", 0x0426, 0x26, 0x04, SIG_W2, 0, 0 },
    { "MCReset", 0x0526, 0x26, 0x05, SIG_VOID, 0, 0 },
    { "MCStatus", 0x0626, 0x26, 0x06, SIG_BOOL2, 0, 0 },
    { "MCGetErrorMsg", 0x0926, 0x26, 0x09, SIG_VOID, 2, sig_tp_1201 },
    { "MCLoadDriver", 0x0A26, 0x26, 0x0A, SIG_VOID, 1, sig_tp_1202 },
    { "MCUnLoadDriver", 0x0B26, 0x26, 0x0B, SIG_VOID, 1, sig_tp_1203 },
    { "MCTimeToBin", 0x0C26, 0x26, 0x0C, SIG_L4, 1, sig_tp_1204 },
    { "MCBinToTime", 0x0D26, 0x26, 0x0D, SIG_L4, 1, sig_tp_1205 },
    { "MCGetTrackTitle", 0x0E26, 0x26, 0x0E, SIG_VOID, 3, sig_tp_1206 },
    { "MCSetTrackTitle", 0x0F26, 0x26, 0x0F, SIG_VOID, 3, sig_tp_1207 },
    { "MCGetProgram", 0x1026, 0x26, 0x10, SIG_VOID, 2, sig_tp_1208 },
    { "MCSetProgram", 0x1126, 0x26, 0x11, SIG_VOID, 2, sig_tp_1209 },
    { "MCGetDiscTitle", 0x1226, 0x26, 0x12, SIG_VOID, 2, sig_tp_1210 },
    { "MCSetDiscTitle", 0x1326, 0x26, 0x13, SIG_VOID, 2, sig_tp_1211 },
    { "MCDStartUp", 0x1426, 0x26, 0x14, SIG_VOID, 3, sig_tp_1212 },
    { "MCDShutDown", 0x1526, 0x26, 0x15, SIG_VOID, 1, sig_tp_1213 },
    { "MCGetFeatures", 0x1626, 0x26, 0x16, SIG_L4, 2, sig_tp_1214 },
    { "MCPlay", 0x1726, 0x26, 0x17, SIG_VOID, 1, sig_tp_1215 },
    { "MCPause", 0x1826, 0x26, 0x18, SIG_VOID, 1, sig_tp_1216 },
    { "MCSendRawData", 0x1926, 0x26, 0x19, SIG_VOID, 2, sig_tp_1217 },
    { "MCGetStatus", 0x1A26, 0x26, 0x1A, SIG_W2, 2, sig_tp_1218 },
    { "MCControl", 0x1B26, 0x26, 0x1B, SIG_VOID, 2, sig_tp_1219 },
    { "MCScan", 0x1C26, 0x26, 0x1C, SIG_VOID, 2, sig_tp_1220 },
    { "MCGetSpeeds", 0x1D26, 0x26, 0x1D, SIG_VOID, 2, sig_tp_1221 },
    { "MCSpeed", 0x1E26, 0x26, 0x1E, SIG_VOID, 2, sig_tp_1222 },
    { "MCStopAt", 0x1F26, 0x26, 0x1F, SIG_VOID, 3, sig_tp_1223 },
    { "MCJog", 0x2026, 0x26, 0x20, SIG_VOID, 3, sig_tp_1224 },
    { "MCSearchTo", 0x2126, 0x26, 0x21, SIG_VOID, 3, sig_tp_1225 },
    { "MCSearchDone", 0x2226, 0x26, 0x22, SIG_BOOL2, 1, sig_tp_1226 },
    { "MCSearchWait", 0x2326, 0x26, 0x23, SIG_VOID, 1, sig_tp_1227 },
    { "MCGetPosition", 0x2426, 0x26, 0x24, SIG_L4, 2, sig_tp_1228 },
    { "MCSetAudio", 0x2526, 0x26, 0x25, SIG_VOID, 2, sig_tp_1229 },
    { "MCGetTimes", 0x2626, 0x26, 0x26, SIG_L4, 2, sig_tp_1230 },
    { "MCGetDiscTOC", 0x2726, 0x26, 0x27, SIG_L4, 2, sig_tp_1231 },
    { "MCGetDiscID", 0x2826, 0x26, 0x28, SIG_L4, 1, sig_tp_1232 },
    { "MCGetNoTracks", 0x2926, 0x26, 0x29, SIG_W2, 1, sig_tp_1233 },
    { "MCRecord", 0x2A26, 0x26, 0x2A, SIG_VOID, 1, sig_tp_1234 },
    { "MCStop", 0x2B26, 0x26, 0x2B, SIG_VOID, 1, sig_tp_1235 },
    { "MCWaitRawData", 0x2C26, 0x26, 0x2C, SIG_VOID, 4, sig_tp_1236 },
    { "MCGetName", 0x2D26, 0x26, 0x2D, SIG_VOID, 2, sig_tp_1237 },
    { "MCSetVolume", 0x2E26, 0x26, 0x2E, SIG_VOID, 3, sig_tp_1238 },
    { "MaleStartUp", 0x0232, 0x32, 0x02, SIG_VOID, 0, 0 },
    { "MaleShutDown", 0x0332, 0x32, 0x03, SIG_VOID, 0, 0 },
    { "MaleVersion", 0x0432, 0x32, 0x04, SIG_W2, 0, 0 },
    { "MaleReset", 0x0532, 0x32, 0x05, SIG_VOID, 0, 0 },
    { "MaleStatus", 0x0632, 0x32, 0x06, SIG_W2, 0, 0 },
    { "MaleSpeak", 0x0932, 0x32, 0x09, SIG_VOID, 4, sig_tp_1244 },
    { "FemaleStartUp", 0x0233, 0x33, 0x02, SIG_VOID, 0, 0 },
    { "FemaleShutDown", 0x0333, 0x33, 0x03, SIG_VOID, 0, 0 },
    { "FemaleVersion", 0x0433, 0x33, 0x04, SIG_W2, 0, 0 },
    { "FemaleReset", 0x0533, 0x33, 0x05, SIG_VOID, 0, 0 },
    { "FemaleStatus", 0x0633, 0x33, 0x06, SIG_W2, 0, 0 },
    { "FemaleSpeak", 0x0933, 0x33, 0x09, SIG_VOID, 4, sig_tp_1250 },
    { "ParseStartUp", 0x0234, 0x34, 0x02, SIG_VOID, 1, sig_tp_1251 },
    { "ParseShutDown", 0x0334, 0x34, 0x03, SIG_VOID, 0, 0 },
    { "ParseVersion", 0x0434, 0x34, 0x04, SIG_W2, 0, 0 },
    { "ParseReset", 0x0534, 0x34, 0x05, SIG_VOID, 0, 0 },
    { "ParseStatus", 0x0634, 0x34, 0x06, SIG_W2, 0, 0 },
    { "Parse", 0x0934, 0x34, 0x09, SIG_W2, 3, sig_tp_1256 },
    { "DictInsert", 0x0A34, 0x34, 0x0A, SIG_VOID, 2, sig_tp_1257 },
    { "DictDelete", 0x0B34, 0x34, 0x0B, SIG_VOID, 1, sig_tp_1258 },
    { "DictDump", 0x0C34, 0x34, 0x0C, SIG_PTR4, 2, sig_tp_1259 },
    { "SetSayGlobals", 0x0D34, 0x34, 0x0D, SIG_VOID, 5, sig_tp_1260 },
    { "DictInit", 0x0E34, 0x34, 0x0E, SIG_VOID, 1, sig_tp_1261 },
    { "Say", 0x0F34, 0x34, 0x0F, SIG_VOID, 1, sig_tp_1262 },
    { "DictActivate", 0x1034, 0x34, 0x10, SIG_VOID, 1, sig_tp_1263 },
    { "SpeechStartUp", 0x0235, 0x35, 0x02, SIG_VOID, 0, 0 },
    { "SpeechShutDown", 0x0335, 0x35, 0x03, SIG_VOID, 0, 0 },
    { "SpeechVersion", 0x0435, 0x35, 0x04, SIG_W2, 0, 0 },
    { "SpeechReset", 0x0535, 0x35, 0x05, SIG_VOID, 0, 0 },
    { "SpeechStatus", 0x0635, 0x35, 0x06, SIG_W2, 0, 0 },
    { "DebugVersion", 0x04FF, 0xFF, 0x04, SIG_W2, 0, 0 },
    { "DebugStatus", 0x06FF, 0xFF, 0x06, SIG_W2, 0, 0 },
    { "DebugStr", 0x09FF, 0xFF, 0x09, SIG_VOID, 0, 0 },
    { "SetMileStone", 0x0AFF, 0xFF, 0x0A, SIG_VOID, 0, 0 },
    { "DebugSetHook", 0x0BFF, 0xFF, 0x0B, SIG_VOID, 0, 0 },
    { "DebugGetInfo", 0x0CFF, 0xFF, 0x0C, SIG_L4, 0, 0 },
};
#define SIG_NTOOLS 1275

/* ===== SECTION: GS/OS CLASS-1 CALLS (54) ===== */
static const sig_gsos_t sig_gsos[] = {
    { "CreateGS", 0x2001, 0xE100A8UL },
    { "DestroyGS", 0x2002, 0xE100A8UL },
    { "OSShutDownGS", 0x2003, 0xE100A8UL },
    { "ChangePathGS", 0x2004, 0xE100A8UL },
    { "SetFileInfoGS", 0x2005, 0xE100A8UL },
    { "GetFileInfoGS", 0x2006, 0xE100A8UL },
    { "JudgeNameGS", 0x2007, 0xE100A8UL },
    { "VolumeGS", 0x2008, 0xE100A8UL },
    { "SetPrefixGS", 0x2009, 0xE100A8UL },
    { "GetPrefixGS", 0x200A, 0xE100A8UL },
    { "ClearBackupBitGS", 0x200B, 0xE100A8UL },
    { "SetSysPrefsGS", 0x200C, 0xE100A8UL },
    { "NullGS", 0x200D, 0xE100A8UL },
    { "ExpandPathGS", 0x200E, 0xE100A8UL },
    { "GetSysPrefsGS", 0x200F, 0xE100A8UL },
    { "OpenGS", 0x2010, 0xE100A8UL },
    { "NewlineGS", 0x2011, 0xE100A8UL },
    { "ReadGS", 0x2012, 0xE100A8UL },
    { "WriteGS", 0x2013, 0xE100A8UL },
    { "CloseGS", 0x2014, 0xE100A8UL },
    { "FlushGS", 0x2015, 0xE100A8UL },
    { "SetMarkGS", 0x2016, 0xE100A8UL },
    { "GetMarkGS", 0x2017, 0xE100A8UL },
    { "SetEOFGS", 0x2018, 0xE100A8UL },
    { "GetEOFGS", 0x2019, 0xE100A8UL },
    { "SetLevelGS", 0x201A, 0xE100A8UL },
    { "GetLevelGS", 0x201B, 0xE100A8UL },
    { "GetDirEntryGS", 0x201C, 0xE100A8UL },
    { "BeginSessionGS", 0x201D, 0xE100A8UL },
    { "EndSessionGS", 0x201E, 0xE100A8UL },
    { "SessionStatusGS", 0x201F, 0xE100A8UL },
    { "GetDevNumberGS", 0x2020, 0xE100A8UL },
    { "FormatGS", 0x2024, 0xE100A8UL },
    { "EraseDiskGS", 0x2025, 0xE100A8UL },
    { "ResetCacheGS", 0x2026, 0xE100A8UL },
    { "GetNameGS", 0x2027, 0xE100A8UL },
    { "GetBootVolGS", 0x2028, 0xE100A8UL },
    { "QuitGS", 0x2029, 0xE100A8UL },
    { "GetVersionGS", 0x202A, 0xE100A8UL },
    { "GetFSTInfoGS", 0x202B, 0xE100A8UL },
    { "DInfoGS", 0x202C, 0xE100A8UL },
    { "DStatusGS", 0x202D, 0xE100A8UL },
    { "DControlGS", 0x202E, 0xE100A8UL },
    { "DReadGS", 0x202F, 0xE100A8UL },
    { "DWriteGS", 0x2030, 0xE100A8UL },
    { "BindIntGS", 0x2031, 0xE100A8UL },
    { "UnbindIntGS", 0x2032, 0xE100A8UL },
    { "FSTSpecificGS", 0x2033, 0xE100A8UL },
    { "FSTSpecific", 0x2033, 0xE100A8UL },
    { "AddNotifyProcGS", 0x2034, 0xE100A8UL },
    { "DelNotifyProcGS", 0x2035, 0xE100A8UL },
    { "DRenameGS", 0x2036, 0xE100A8UL },
    { "GetStdRefNumGS", 0x2037, 0xE100A8UL },
    { "GetRefNumGS", 0x2038, 0xE100A8UL },
    { "GetRefInfoGS", 0x2039, 0xE100A8UL },
    { "SetStdRefNumGS", 0x203A, 0xE100A8UL },
};
#define SIG_NGSOS 56

/* ===== SECTION: STRUCT TYPEDEFS (146) ===== */
static const sig_field_t sig_sf_0[] = {
    { "Word", "recordSize", 0, 2 },
    { "Word", "reservedForBank", 2, 2 },
    { "Word", "reservedForDP", 4, 2 },
    { "Word", "reservedForResApp", 6, 2 },
    { "LongWord", "reservedForUpdateHandle", 8, 4 },
    { "LongWord", "reservedForEndUpdatePort", 12, 4 },
    { "LongWord", "reservedForWindoidLayer", 16, 4 },
    { "Word", "sysWindMinHeight", 20, 2 },
    { "Word", "sysWindMinWidth", 22, 2 },
    { "Ptr", "NDASysWindPtr", 24, 4 },
};
static const sig_field_t sig_sf_1[] = {
    { "ProcPtr", "EndSeq", 0, 4 },
    { "ProcPtr", "UserMeter", 4, 4 },
    { "ProcPtr", "Mstart", 8, 4 },
    { "ProcPtr", "Mstop", 12, 4 },
    { "ProcPtr", "PacketIn", 16, 4 },
    { "ProcPtr", "SeqEvent", 20, 4 },
    { "ProcPtr", "SysEx", 24, 4 },
    { "ProcPtr", "PacketOut", 28, 4 },
    { "ProcPtr", "PgmChange", 32, 4 },
    { "ProcPtr", "Mcontinue", 36, 4 },
    { "ProcPtr", "SMarker", 40, 4 },
    { "ProcPtr", "RecBufFull", 44, 4 },
    { "ProcPtr", "Reserved1", 48, 4 },
    { "ProcPtr", "Reserved2", 52, 4 },
};
static const sig_field_t sig_sf_2[] = {
    { "Word", "pCount", 0, 2 },
    { "GSString255Ptr", "pathname", 2, 4 },
    { "GSString255Ptr", "newPathname", 6, 4 },
    { "Word", "flags", 10, 2 },
};
static const sig_field_t sig_sf_3[] = {
    { "int", "pCount", 0, 2 },
    { "int", "reserved", 2, 2 },
    { "int", "vector", 4, 2 },
    { "void*", "procPtr", 6, 4 },
    { "void*", "oldprocPtr", 10, 4 },
};
static const sig_field_t sig_sf_4[] = {
    { "int", "reserved", 0, 2 },
    { "int", "vector", 2, 2 },
    { "void*", "procPtr", 4, 4 },
    { "void*", "oldprocPtr", 8, 4 },
};
static const sig_field_t sig_sf_5[] = {
    { "int", "pCount", 0, 2 },
    { "int", "ch", 2, 2 },
};
static const sig_field_t sig_sf_6[] = {
    { "Word", "pCount", 0, 2 },
    { "GSString255Ptr", "pathname", 2, 4 },
    { "Word", "access", 6, 2 },
    { "Word", "fileType", 8, 2 },
    { "LongWord", "auxType", 10, 4 },
    { "Word", "storageType", 14, 2 },
    { "LongWord", "eof", 16, 4 },
    { "LongWord", "resourceEOF", 20, 4 },
};
static const sig_field_t sig_sf_7[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "devNum", 2, 2 },
    { "Word", "code", 4, 2 },
    { "Pointer", "list", 6, 4 },
    { "LongWord", "requestCount", 10, 4 },
    { "LongWord", "transferCount", 14, 4 },
};
static const sig_field_t sig_sf_8[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "devNum", 2, 2 },
    { "Pointer", "buffer", 4, 4 },
    { "LongWord", "requestCount", 8, 4 },
    { "LongWord", "startingBlock", 12, 4 },
    { "Word", "blockSize", 16, 2 },
    { "LongWord", "transferCount", 18, 4 },
};
static const sig_field_t sig_sf_9[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "devNum", 2, 2 },
    { "ResultBuf32Ptr", "devName", 4, 4 },
    { "Word", "characteristics", 8, 2 },
    { "LongWord", "totalBlocks", 10, 4 },
    { "Word", "slotNum", 14, 2 },
    { "Word", "unitNum", 16, 2 },
    { "Word", "version", 18, 2 },
    { "Word", "deviceID", 20, 2 },
    { "Word", "headLink", 22, 2 },
    { "Word", "forwardLink", 24, 2 },
    { "Pointer", "extendedDIBPtr", 26, 4 },
};
static const sig_field_t sig_sf_10[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "devNum", 2, 2 },
    { "GSString32Ptr", "strPtr", 4, 4 },
};
static const sig_field_t sig_sf_11[] = {
    { "LongWord", "reserved", 0, 4 },
    { "Word", "messageType", 4, 2 },
    { "Word", "drawType", 6, 2 },
};
static const sig_field_t sig_sf_12[] = {
    { "Word", "pCount", 0, 2 },
    { "GSString32Ptr", "devName", 2, 4 },
    { "Word", "devNum", 6, 2 },
};
static const sig_field_t sig_sf_13[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "refNum", 2, 2 },
    { "Word", "flags", 4, 2 },
    { "Word", "base", 6, 2 },
    { "Word", "displacement", 8, 2 },
    { "ResultBuf255Ptr", "name", 10, 4 },
    { "Word", "entryNum", 14, 2 },
    { "Word", "fileType", 16, 2 },
    { "Longint", "eof", 18, 4 },
    { "LongWord", "blockCount", 22, 4 },
    { "TimeRec", "createDateTime", 26, 8 },
    { "TimeRec", "modDateTime", 34, 8 },
    { "Word", "access", 42, 2 },
    { "LongWord", "auxType", 44, 4 },
    { "Word", "fileSysID", 48, 2 },
    { "ResultBuf255Ptr", "optionList", 50, 4 },
    { "LongWord", "resourceEOF", 54, 4 },
    { "LongWord", "resourceBlocks", 58, 4 },
};
static const sig_field_t sig_sf_14[] = {
    { "int", "pCount", 0, 2 },
    { "int", "device", 2, 2 },
    { "int", "direct", 4, 2 },
};
static const sig_field_t sig_sf_15[] = {
    { "int", "device", 0, 2 },
    { "int", "direct", 2, 2 },
};
static const sig_field_t sig_sf_16[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "refNum", 2, 2 },
    { "LongWord", "eof", 4, 4 },
};
static const sig_field_t sig_sf_17[] = {
    { "byte", "AttackLevel", 0, 1 },
    { "byte", "AttackRate", 1, 1 },
    { "byte", "Decay1Level", 2, 1 },
    { "byte", "Decay1Rate", 3, 1 },
    { "byte", "Decay2Level", 4, 1 },
    { "byte", "Decay2Rate", 5, 1 },
    { "byte", "SustainLevel", 6, 1 },
    { "byte", "Decay3Rate", 7, 1 },
    { "byte", "Release1Level", 8, 1 },
    { "byte", "Release1Rate", 9, 1 },
    { "byte", "Release2Level", 10, 1 },
    { "byte", "Release2Rate", 11, 1 },
    { "byte", "Release3Rate", 12, 1 },
    { "byte", "DecayGain", 13, 1 },
    { "byte", "VelocityGain", 14, 1 },
    { "byte", "PitchBendRange", 15, 1 },
};
static const sig_field_t sig_sf_18[] = {
    { "int", "pCount", 0, 2 },
    { "int", "error", 2, 2 },
};
static const sig_field_t sig_sf_19[] = {
    { "int", "error", 0, 2 },
};
static const sig_field_t sig_sf_20[] = {
    { "int", "pCount", 0, 2 },
    { "int", "flag", 2, 2 },
    { "char*", "comm", 4, 4 },
};
static const sig_field_t sig_sf_21[] = {
    { "int", "flag", 0, 2 },
    { "char*", "comm", 2, 4 },
};
static const sig_field_t sig_sf_22[] = {
    { "int", "pCount", 0, 2 },
    { "void*", "inName", 2, 4 },
    { "void*", "outName", 6, 4 },
};
static const sig_field_t sig_sf_23[] = {
    { "Word", "pCount", 0, 2 },
    { "GSString255Ptr", "inputPath", 2, 4 },
    { "ResultBuf255Ptr", "outputPath", 6, 4 },
    { "Word", "flags", 10, 2 },
};
static const sig_field_t sig_sf_24[] = {
    { "char*", "pathname", 0, 4 },
};
static const sig_field_t sig_sf_25[] = {
    { "int", "pCount", 0, 2 },
    { "char*", "name", 2, 4 },
    { "int", "flags", 6, 2 },
};
static const sig_field_t sig_sf_26[] = {
    { "char*", "name", 0, 4 },
    { "int", "flags", 4, 2 },
};
static const sig_field_t sig_sf_28[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "fstNum", 2, 2 },
    { "Word", "fileSysID", 4, 2 },
    { "ResultBuf255Ptr", "fstName", 6, 4 },
    { "Word", "version", 10, 2 },
    { "Word", "attributes", 12, 2 },
    { "Word", "blockSize", 14, 2 },
    { "LongWord", "maxVolSize", 16, 4 },
    { "LongWord", "maxFileSize", 20, 4 },
};
static const sig_field_t sig_sf_29[] = {
    { "int", "pCount", 0, 2 },
    { "int", "action", 2, 2 },
    { "int", "index", 4, 2 },
    { "int", "flags", 6, 2 },
    { "void*", "fileHandle", 8, 4 },
    { "void*", "pathName", 12, 4 },
    { "int", "access", 16, 2 },
    { "int", "fileType", 18, 2 },
    { "long", "auxType", 20, 4 },
    { "int", "storageType", 24, 2 },
    { "char", "createDate", 26, 8 },
    { "char", "modDate", 34, 8 },
    { "void*", "option", 42, 4 },
    { "long", "fileLength", 46, 4 },
    { "long", "blocksUsed", 50, 4 },
};
static const sig_field_t sig_sf_30[] = {
    { "int", "action", 0, 2 },
    { "int", "index", 2, 2 },
    { "int", "flags", 4, 2 },
    { "void*", "file_handle", 6, 4 },
    { "long", "file_length", 10, 4 },
    { "char*", "pathname", 14, 4 },
    { "int", "access", 18, 2 },
    { "int", "file_type", 20, 2 },
    { "long", "aux_type", 22, 4 },
    { "int", "storage", 26, 2 },
    { "int", "create_date", 28, 2 },
    { "int", "create_time", 30, 2 },
    { "int", "mod_date", 32, 2 },
    { "int", "mod_time", 34, 2 },
    { "long", "blocks_used", 36, 4 },
};
static const sig_field_t sig_sf_31[] = {
    { "Word", "pCount", 0, 2 },
    { "GSString255Ptr", "pathname", 2, 4 },
    { "Word", "access", 6, 2 },
    { "Word", "fileType", 8, 2 },
    { "LongWord", "auxType", 10, 4 },
    { "Word", "storageType", 14, 2 },
    { "TimeRec", "createDateTime", 16, 8 },
    { "TimeRec", "modDateTime", 24, 8 },
    { "ResultBuf255Ptr", "optionList", 32, 4 },
    { "LongWord", "eof", 36, 4 },
    { "LongWord", "blocksUsed", 40, 4 },
    { "LongWord", "resourceEOF", 44, 4 },
    { "LongWord", "resourceBlocks", 48, 4 },
};
static const sig_field_t sig_sf_32[] = {
    { "Word", "pCount", 0, 2 },
    { "GSString32Ptr", "devName", 2, 4 },
    { "GSString32Ptr", "volName", 6, 4 },
    { "Word", "fileSysID", 10, 2 },
    { "Word", "reqFileSysID", 12, 2 },
    { "Word", "flags", 14, 2 },
    { "ResultBuf255Ptr", "realVolName", 16, 4 },
};
static const sig_field_t sig_sf_33[] = {
    { "Word", "length", 0, 2 },
    { "char", "text", 2, 255 },
};
static const sig_field_t sig_sf_34[] = {
    { "Word", "length", 0, 2 },
    { "char", "text", 2, 32 },
};
static const sig_field_t sig_sf_35[] = {
    { "int", "pCount", 0, 2 },
    { "int", "index", 2, 2 },
    { "int", "restart", 4, 2 },
    { "int", "reserved", 6, 2 },
    { "int", "command", 8, 2 },
    { "char", "name", 10, 16 },
};
static const sig_field_t sig_sf_36[] = {
    { "int", "pCount", 0, 2 },
    { "void*", "sFile", 2, 4 },
    { "void*", "dFile", 6, 4 },
    { "void*", "parms", 10, 4 },
    { "void*", "iString", 14, 4 },
    { "char", "merr", 18, 1 },
    { "char", "merrf", 19, 1 },
    { "char", "lops", 20, 1 },
    { "char", "kflag", 21, 1 },
    { "unsigned long", "mFlags", 22, 4 },
    { "unsigned long", "pFlags", 26, 4 },
    { "unsigned long", "org", 30, 4 },
};
static const sig_field_t sig_sf_37[] = {
    { "char*", "sfile", 0, 4 },
    { "char*", "dfile", 4, 4 },
    { "char*", "parms", 8, 4 },
    { "char*", "istring", 12, 4 },
    { "char", "merr", 16, 1 },
    { "char", "merrf", 17, 1 },
    { "char", "lops", 18, 1 },
    { "char", "kflag", 19, 1 },
    { "unsigned long", "mflags", 20, 4 },
    { "unsigned long", "pflags", 24, 4 },
    { "unsigned long", "org", 28, 4 },
};
static const sig_field_t sig_sf_38[] = {
    { "int", "pCount", 0, 2 },
    { "int", "lang", 2, 2 },
};
static const sig_field_t sig_sf_39[] = {
    { "msDirectPagePtr", "directPage", 0, 4 },
    { "long", "reserved", 4, 4 },
};
static const sig_field_t sig_sf_40[] = {
    { "Word", "pCount", 0, 2 },
    { "ResultBuf255Ptr", "dataBuffer", 2, 4 },
    { "Word", "userID", 6, 2 },
};
static const sig_field_t sig_sf_41[] = {
    { "Word", "pCount", 0, 2 },
    { "GSString255Ptr", "pathname", 2, 4 },
    { "Word", "refNum", 6, 2 },
    { "Word", "access", 8, 2 },
    { "Word", "resNum", 10, 2 },
    { "Boolean", "caseSense", 12, 2 },
    { "Word", "displacement", 14, 2 },
};
static const sig_field_t sig_sf_42[] = {
    { "int", "index", 0, 2 },
    { "int", "restart", 2, 2 },
    { "int", "reserved", 4, 2 },
    { "int", "command", 6, 2 },
    { "char", "name", 8, 16 },
};
static const sig_field_t sig_sf_43[] = {
    { "int", "output_type", 0, 2 },
    { "long", "output_addr", 2, 4 },
    { "int", "error_type", 6, 2 },
    { "long", "error_addr", 8, 4 },
    { "int", "input_type", 12, 2 },
    { "long", "input_addr", 14, 4 },
};
static const sig_field_t sig_sf_44[] = {
    { "int", "lang", 0, 2 },
};
static const sig_field_t sig_sf_45[] = {
    { "char*", "var_name", 0, 4 },
    { "char*", "value", 4, 4 },
};
static const sig_field_t sig_sf_46[] = {
    { "word", "ButtonID", 0, 2 },
    { "word", "CardID", 2, 2 },
    { "handle", "ScriptHand", 4, 4 },
    { "longword", "ScriptLength", 8, 4 },
    { "wdString*", "TextPassedPtr", 12, 4 },
    { "ptr", "CallBack", 16, 4 },
    { "word", "Version", 20, 2 },
    { "word", "MemoryID", 22, 2 },
    { "word", "Command", 24, 2 },
    { "word", "SubCommand", 26, 2 },
    { "longword", "CP1", 28, 4 },
    { "longword", "CP2", 32, 4 },
    { "longword", "CP3", 36, 4 },
    { "longword", "CP4", 40, 4 },
    { "longword", "CP5", 44, 4 },
};
static const sig_field_t sig_sf_47[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "refNum", 2, 2 },
    { "Pointer", "dataBuffer", 4, 4 },
    { "LongWord", "requestCount", 8, 4 },
    { "LongWord", "transferCount", 12, 4 },
    { "Word", "cachePriority", 16, 2 },
};
static const sig_field_t sig_sf_48[] = {
    { "int", "pCount", 0, 2 },
    { "void*", "wFile", 2, 4 },
    { "int", "flags", 6, 2 },
};
static const sig_field_t sig_sf_49[] = {
    { "char*", "w_file", 0, 4 },
    { "int", "flags", 4, 2 },
};
static const sig_field_t sig_sf_50[] = {
    { "EnvelopeRec", "gen1EnvRec", 0, 16 },
    { "WavelistRec", "gen1WaveRecs", 16, 128 },
    { "EnvelopeRec", "gen2EnvRec", 144, 16 },
    { "WavelistRec", "gen2WaveRecs", 160, 128 },
};
static const sig_field_t sig_sf_51[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "intNum", 2, 2 },
    { "Word", "vrn", 4, 2 },
    { "ProcPtr", "intCode", 6, 4 },
};
static const sig_field_t sig_sf_52[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "fileSysID", 2, 2 },
    { "Word", "nameType", 4, 2 },
    { "Pointer", "syntax", 6, 4 },
    { "Word", "maxLen", 10, 2 },
    { "ResultBuf255Ptr", "name", 12, 4 },
    { "Word", "nameFlags", 16, 2 },
};
static const sig_field_t sig_sf_53[] = {
    { "int", "pCount", 0, 2 },
    { "int", "key", 2, 2 },
    { "int", "modifiers", 4, 2 },
    { "int", "available", 6, 2 },
};
static const sig_field_t sig_sf_54[] = {
    { "int", "key", 0, 2 },
    { "int", "modifiers", 2, 2 },
    { "int", "available", 4, 2 },
};
static const sig_field_t sig_sf_55[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "level", 2, 2 },
    { "Word", "levelMode", 4, 2 },
};
static const sig_field_t sig_sf_56[] = {
    { "word", "measureNumber", 0, 2 },
    { "word", "beatNumber", 2, 2 },
    { "word", "msRemainder", 4, 2 },
};
static const sig_field_t sig_sf_57[] = {
    { "long", "reserved", 0, 4 },
    { "Word", "messageType", 4, 2 },
    { "Word", "printFlag", 6, 2 },
    { "wString", "fileNames", 8, 257 },
};
static const sig_field_t sig_sf_58[] = {
    { "Word", "pCount", 0, 2 },
    { "GSString255Ptr", "pathname", 2, 4 },
};
static const sig_field_t sig_sf_59[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "refNum", 2, 2 },
    { "Word", "enableMask", 4, 2 },
    { "Word", "numChars", 6, 2 },
    { "Pointer", "newlineTable", 8, 4 },
};
static const sig_field_t sig_sf_60[] = {
    { "int", "pCount", 0, 2 },
    { "void*", "pathName", 2, 4 },
    { "int", "access", 6, 2 },
    { "int", "fileType", 8, 2 },
    { "long", "auxType", 10, 4 },
    { "int", "storageType", 14, 2 },
    { "char", "createDate", 16, 8 },
    { "char", "modDate", 24, 8 },
    { "void*", "option", 32, 4 },
    { "long", "eof", 36, 4 },
    { "long", "blocksUsed", 40, 4 },
    { "long", "resourceeof", 44, 4 },
    { "long", "resourceBlocks", 48, 4 },
};
static const sig_field_t sig_sf_61[] = {
    { "char*", "nextfile", 0, 4 },
};
static const sig_field_t sig_sf_62[] = {
    { "Word", "pCount", 0, 2 },
    { "ProcPtr", "procPointer", 2, 4 },
};
static const sig_field_t sig_sf_63[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "shutdownFlag", 2, 2 },
};
static const sig_field_t sig_sf_64[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "refNum", 2, 2 },
    { "GSString255Ptr", "pathname", 4, 4 },
    { "Word", "requestAccess", 8, 2 },
    { "Word", "resourceNumber", 10, 2 },
    { "Word", "access", 12, 2 },
    { "Word", "fileType", 14, 2 },
    { "LongWord", "auxType", 16, 4 },
    { "Word", "storageType", 20, 2 },
    { "TimeRec", "createDateTime", 22, 8 },
    { "TimeRec", "modDateTime", 30, 8 },
    { "ResultBuf255Ptr", "optionList", 38, 4 },
    { "LongWord", "eof", 42, 4 },
    { "LongWord", "blocksUsed", 46, 4 },
    { "LongWord", "resourceEOF", 50, 4 },
    { "LongWord", "resourceBlocks", 54, 4 },
};
static const sig_field_t sig_sf_65[] = {
    { "Word", "paramLength", 0, 2 },
    { "Word", "wFrameBits", 2, 2 },
    { "Pointer", "wTitle", 4, 4 },
    { "LongWord", "wRefCon", 8, 4 },
    { "Rect", "wZoom", 12, 8 },
    { "WindColorPtr", "wColor", 20, 4 },
    { "Word", "wYOrigin", 24, 2 },
    { "Word", "wXOrigin", 26, 2 },
    { "Word", "wDataH", 28, 2 },
    { "Word", "wDataW", 30, 2 },
    { "Word", "wMaxH", 32, 2 },
    { "Word", "wMaxW", 34, 2 },
    { "Word", "wScrollVer", 36, 2 },
    { "Word", "wScrollHor", 38, 2 },
    { "Word", "wPageVer", 40, 2 },
    { "Word", "wPageHor", 42, 2 },
    { "LongWord", "wInfoRefCon", 44, 4 },
    { "Word", "wInfoHeight", 48, 2 },
    { "LongProcPtr", "wFrameDefProc", 50, 4 },
    { "VoidProcPtr", "wInfoDefProc", 54, 4 },
    { "VoidProcPtr", "wContDefProc", 58, 4 },
    { "Rect", "wPosition", 62, 8 },
    { "WindowPtr", "wPlane", 70, 4 },
    { "WindRecPtr", "wStorage", 74, 4 },
};
static const sig_field_t sig_sf_66[] = {
    { "int", "pCount", 0, 2 },
};
static const sig_field_t sig_sf_67[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "refNum", 2, 2 },
    { "LongWord", "position", 4, 4 },
};
static const sig_field_t sig_sf_68[] = {
    { "int", "pCount", 0, 2 },
};
static const sig_field_t sig_sf_69[] = {
    { "Word", "pCount", 0, 2 },
    { "GSString255Ptr", "pathname", 2, 4 },
    { "Word", "flags", 6, 2 },
};
static const sig_field_t sig_sf_70[] = {
    { "int", "pCount", 0, 2 },
    { "void*", "name", 2, 4 },
    { "void*", "value", 6, 4 },
    { "int", "index", 10, 2 },
    { "int", "export", 12, 2 },
};
static const sig_field_t sig_sf_71[] = {
    { "int", "pCount", 0, 2 },
    { "int", "key", 2, 2 },
    { "int", "modifiers", 4, 2 },
};
static const sig_field_t sig_sf_72[] = {
    { "int", "key", 0, 2 },
    { "int", "modifiers", 2, 2 },
};
static const sig_field_t sig_sf_73[] = {
    { "int", "pCount", 0, 2 },
    { "void*", "name", 2, 4 },
    { "void*", "value", 6, 4 },
    { "int", "export", 10, 2 },
};
static const sig_field_t sig_sf_74[] = {
    { "char*", "var_name", 0, 4 },
    { "char*", "value", 4, 4 },
    { "int", "index", 8, 2 },
};
static const sig_field_t sig_sf_75[] = {
    { "int", "pCount", 0, 2 },
    { "int", "device", 2, 2 },
    { "int", "append", 4, 2 },
    { "void*", "file", 6, 4 },
};
static const sig_field_t sig_sf_76[] = {
    { "int", "device", 0, 2 },
    { "int", "append", 2, 2 },
    { "char*", "file", 4, 4 },
};
static const sig_field_t sig_sf_77[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "refNum", 2, 2 },
    { "Word", "access", 4, 2 },
    { "ResultBuf255Ptr", "pathname", 6, 4 },
    { "Word", "resourceNumber", 10, 2 },
    { "Word", "level", 12, 2 },
};
static const sig_field_t sig_sf_78[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "refNum", 2, 2 },
};
static const sig_field_t sig_sf_79[] = {
    { "Word", "bufSize", 0, 2 },
    { "GSString255", "bufString", 2, 257 },
};
static const sig_field_t sig_sf_80[] = {
    { "Word", "bufSize", 0, 2 },
    { "GSString32", "bufString", 2, 34 },
};
static const sig_field_t sig_sf_81[] = {
    { "Boolean", "good", 0, 2 },
    { "Word", "fileType", 2, 2 },
    { "Word", "auxFileType", 4, 2 },
    { "char", "filename", 6, 16 },
    { "char", "fullPathname", 22, 129 },
};
static const sig_field_t sig_sf_82[] = {
    { "byte", "TrackNum", 0, 1 },
    { "byte", "TimeStampHigh", 1, 1 },
    { "byte", "TimeStampLow", 2, 1 },
    { "byte", "TimeStampMid", 3, 1 },
    { "byte", "DataByteCount", 4, 1 },
    { "byte", "MIDIStat", 5, 1 },
    { "byte", "DataByte1", 6, 1 },
    { "byte", "DataByte2", 7, 1 },
};
static const sig_field_t sig_sf_83[] = {
    { "pointer", "PbufStart", 0, 4 },
    { "long", "Reserved", 4, 4 },
    { "pointer", "RbufStart", 8, 4 },
    { "pointer", "RbufEnd", 12, 4 },
    { "word", "SeqFlags", 16, 2 },
    { "long", "theClock", 18, 4 },
};
static const sig_field_t sig_sf_84[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "status", 2, 2 },
};
static const sig_field_t sig_sf_85[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "refNum", 2, 2 },
    { "Word", "base", 4, 2 },
    { "LongWord", "displacement", 6, 4 },
};
static const sig_field_t sig_sf_86[] = {
    { "int", "pCount", 0, 2 },
    { "int", "flag", 2, 2 },
};
static const sig_field_t sig_sf_87[] = {
    { "int", "stop", 0, 2 },
};
static const sig_field_t sig_sf_88[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "prefixNum", 2, 2 },
    { "Word", "refNum", 4, 2 },
};
static const sig_field_t sig_sf_89[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "preferences", 2, 2 },
};
static const sig_field_t sig_sf_90[] = {
    { "Ptr", "TEStyleDesc", 0, 4 },
};
static const sig_field_t sig_sf_91[] = {
    { "Ptr", "TETextDesc", 0, 4 },
};
static const sig_field_t sig_sf_92[] = {
    { "int", "pCount", 0, 2 },
    { "void*", "name", 2, 4 },
};
static const sig_field_t sig_sf_93[] = {
    { "char*", "name", 0, 4 },
};
static const sig_field_t sig_sf_94[] = {
    { "int", "pCount", 0, 2 },
    { "char", "version", 2, 4 },
};
static const sig_field_t sig_sf_95[] = {
    { "char", "version", 0, 4 },
};
static const sig_field_t sig_sf_96[] = {
    { "Word", "pCount", 0, 2 },
    { "Word", "version", 2, 2 },
};
static const sig_field_t sig_sf_97[] = {
    { "Word", "pCount", 0, 2 },
    { "GSString32Ptr", "devName", 2, 4 },
    { "ResultBuf255Ptr", "volName", 6, 4 },
    { "LongWord", "totalBlocks", 10, 4 },
    { "LongWord", "freeBlocks", 14, 4 },
    { "Word", "fileSysID", 18, 2 },
    { "Word", "blockSize", 20, 2 },
    { "Word", "characteristics", 22, 2 },
    { "Word", "deviceID", 24, 2 },
};
static const sig_field_t sig_sf_98[] = {
    { "byte", "TopKey", 0, 1 },
    { "byte", "OscConfig", 1, 1 },
    { "byte", "Stereo", 2, 1 },
    { "byte", "Detune", 3, 1 },
    { "byte", "WaveAddrA", 4, 1 },
    { "byte", "WaveSizeA", 5, 1 },
    { "byte", "VolumeA", 6, 1 },
    { "byte", "OctaveA", 7, 1 },
    { "byte", "SemitoneA", 8, 1 },
    { "byte", "FineTuneA", 9, 1 },
    { "byte", "WaveAddrB", 10, 1 },
    { "byte", "WaveSizeB", 11, 1 },
    { "byte", "VolumeB", 12, 1 },
    { "byte", "OctaveB", 13, 1 },
    { "byte", "SemitoneB", 14, 1 },
    { "byte", "FineTuneB", 15, 1 },
};
static const sig_field_t sig_sf_99[] = {
    { "Word", "frameColor", 0, 2 },
    { "Word", "titleColor", 2, 2 },
    { "Word", "tBarColor", 4, 2 },
    { "Word", "growColor", 6, 2 },
    { "Word", "infoColor", 8, 2 },
};
static const sig_field_t sig_sf_100[] = {
    { "Word", "lineW", 0, 2 },
    { "Word", "titleHeight", 2, 2 },
    { "Word", "titleYPos", 4, 2 },
    { "Word", "closeHeight", 6, 2 },
    { "Word", "closeWidth", 8, 2 },
    { "LongWord", "defWindClr", 10, 4 },
    { "LongWord", "windIconFont", 14, 4 },
    { "Word", "screenMode", 18, 2 },
    { "Byte", "pattern", 20, 32 },
    { "Word", "callerDPage", 52, 2 },
    { "Word", "callerDataB", 54, 2 },
};
static const sig_field_t sig_sf_101[] = {
    { "Word", "p1Length", 0, 2 },
    { "Word", "p1Frame", 2, 2 },
    { "Pointer", "p1Title", 4, 4 },
    { "LongWord", "p1RefCon", 8, 4 },
    { "Rect", "p1ZoomRect", 12, 8 },
    { "WindColorPtr", "p1ColorTable", 20, 4 },
    { "Word", "p1YOrigin", 24, 2 },
    { "Word", "p1XOrigin", 26, 2 },
    { "Word", "p1DataHeight", 28, 2 },
    { "Word", "p1DataWidth", 30, 2 },
    { "Word", "p1MaxHeight", 32, 2 },
    { "Word", "p1MaxWidth", 34, 2 },
    { "Word", "p1VerScroll", 36, 2 },
    { "Word", "p1HorScroll", 38, 2 },
    { "Word", "p1VerPage", 40, 2 },
    { "Word", "p1HorPage", 42, 2 },
    { "LongWord", "p1InfoText", 44, 4 },
    { "Word", "p1InfoHeight", 48, 2 },
    { "LongProcPtr", "p1DefProc", 50, 4 },
    { "VoidProcPtr", "p1InfoDraw", 54, 4 },
    { "VoidProcPtr", "p1ContentDraw", 58, 4 },
    { "Rect", "p1Position", 62, 8 },
    { "WindowPtr", "p1Plane", 70, 4 },
    { "Long", "p1ControlList", 74, 4 },
    { "Word", "p1InDesc", 78, 2 },
};
static const sig_field_t sig_sf_102[] = {
    { "GrafPort", "port", 0, 170 },
    { "ProcPtr", "wDefProc", 170, 4 },
    { "LongWord", "wRefCon", 174, 4 },
    { "ProcPtr", "wContDraw", 178, 4 },
    { "LongWord", "wReserved", 182, 4 },
    { "RegionHndl", "wStrucRgn", 186, 4 },
    { "RegionHndl", "wContRgn", 190, 4 },
    { "RegionHndl", "wUpdateRgn", 194, 4 },
    { "CtlRecHndl", "wControls", 198, 4 },
    { "CtlRecHndl", "wFrameCtrls", 202, 4 },
    { "Word", "wFrame", 206, 2 },
};
static const sig_field_t sig_sf_103[] = {
    { "int", "ch", 0, 2 },
};
static const sig_field_t sig_sf_104[] = {
    { "int", "quot", 0, 2 },
    { "int", "rem", 2, 2 },
};
static const sig_field_t sig_sf_105[] = {
    { "word", "pCount", 0, 2 },
    { "ptr", "sourcePathname", 2, 4 },
    { "ptr", "destinationPathname", 6, 4 },
};
static const sig_field_t sig_sf_106[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "abortFlag", 2, 2 },
};
static const sig_field_t sig_sf_107[] = {
    { "word", "pCount", 0, 2 },
    { "pointer", "pathname", 2, 4 },
    { "RectPtr", "zoomRect", 6, 4 },
    { "word", "filetype", 10, 2 },
    { "long", "auxtype", 12, 4 },
    { "word", "modifiers", 16, 2 },
    { "iconObjHandle", "theIconObj", 18, 4 },
    { "word", "printFlag", 22, 2 },
};
static const sig_field_t sig_sf_108[] = {
    { "word", "pCount", 0, 2 },
    { "ptr", "oldPathname", 2, 4 },
    { "ptr", "newPathname", 6, 4 },
    { "word", "filetype", 10, 2 },
    { "long", "auxtype", 12, 4 },
};
static const sig_field_t sig_sf_109[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "abortFlag", 2, 2 },
};
static const sig_field_t sig_sf_110[] = {
    { "word", "pCount", 0, 2 },
    { "long", "versNum", 2, 4 },
    { "word", "finderUserID", 6, 2 },
    { "word", "iconObjectSize", 8, 2 },
};
static const sig_field_t sig_sf_111[] = {
    { "word", "pCount", 0, 2 },
    { "word", "message", 2, 2 },
    { "word", "modifiers", 4, 2 },
};
static const sig_field_t sig_sf_112[] = {
    { "word", "pCount", 0, 2 },
    { "word", "menuItemID", 2, 2 },
    { "word", "menuID", 4, 2 },
    { "word", "modifiers", 6, 2 },
};
static const sig_field_t sig_sf_113[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "abortItFlag", 2, 2 },
};
static const sig_field_t sig_sf_114[] = {
    { "iconObjHandle", "windIcons", 0, 4 },
    { "word", "windID", 4, 2 },
    { "word", "windView", 6, 2 },
    { "iconObjHandle", "windIc", 8, 4 },
    { "iconObjHandle", "windDiskIc", 12, 4 },
    { "word", "windItems", 16, 2 },
    { "long", "windUsed", 18, 4 },
    { "long", "windFree", 22, 4 },
    { "word", "windFST", 26, 2 },
    { "word", "windAccess", 28, 2 },
    { "word", "windDirty", 30, 2 },
    { "char", "windTitle", 32, 54 },
    { "word", "windMenuItem", 86, 2 },
    { "char", "windMenuText", 88, 52 },
    { "TimeRec", "windDate", 140, 8 },
    { "char", "windPath", 148, 991 },
};
static const sig_field_t sig_sf_115[] = {
    { "iconObjHandle", "icNext", 0, 4 },
    { "iconObjHandle", "icLast", 4, 4 },
    { "WindowPtr", "icMom", 8, 4 },
    { "WindowPtr", "icWind", 12, 4 },
    { "iconObjHandle", "icDisk", 16, 4 },
    { "long", "icFlag", 20, 4 },
    { "word", "icFType", 24, 2 },
    { "long", "icFileInfo", 26, 4 },
    { "char*", "icKind", 30, 4 },
    { "word", "icy", 34, 2 },
    { "word", "icx", 36, 2 },
    { "word", "icTextY", 38, 2 },
    { "word", "icTitleLen", 40, 2 },
    { "char", "icName", 42, 34 },
    { "word", "icLocalAccess", 76, 2 },
    { "word", "icForked", 78, 2 },
    { "long", "icFBlocks", 80, 4 },
    { "long", "icFBytes", 84, 4 },
    { "TimeRec", "icCDate", 88, 8 },
    { "TimeRec", "icMDate", 96, 8 },
    { "long", "icIcon", 104, 4 },
    { "long", "icSmallIcon", 108, 4 },
    { "Handle", "icRBundle", 112, 4 },
    { "long", "icOneDocOffset", 116, 4 },
    { "WindowPtr", "icInfo", 120, 4 },
    { "word", "icDevNum", 124, 2 },
    { "word", "icDevInfo", 126, 2 },
    { "word", "icOptionList", 128, 2 },
    { "word", "icFST", 130, 2 },
    { "char", "bodyOfOptionList", 132, 36 },
    { "long", "icNetworkAccess", 168, 4 },
};
static const sig_field_t sig_sf_116[] = {
    { "long", "quot", 0, 4 },
    { "long", "rem", 4, 4 },
};
static const sig_field_t sig_sf_117[] = {
    { "word", "MpacketStat", 0, 2 },
    { "word", "MpacketData1", 2, 2 },
    { "word", "MpacketData2", 4, 2 },
    { "byte", "SeqClockFrac", 6, 1 },
    { "long", "SeqClockInt", 7, 4 },
    { "byte", "SeqItemStat", 11, 1 },
    { "byte", "SeqItemData1", 12, 1 },
    { "byte", "SeqItemData2", 13, 1 },
    { "byte", "MetroVol", 14, 1 },
    { "word", "MetroFreq", 15, 2 },
    { "byte", "SeqItemTrack", 17, 1 },
    { "byte", "reserved6", 18, 1 },
    { "byte", "PacketBytes", 19, 1 },
};
static const sig_field_t sig_sf_118[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_119[] = {
    { "word", "addHow", 0, 2 },
    { "ptr", "pathnamePtr", 2, 4 },
    { "ptr", "desktopPathnamePtr", 6, 4 },
    { "long", "rBundleID", 10, 4 },
};
static const sig_field_t sig_sf_120[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_121[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
    { "word", "menuItemID", 4, 2 },
    { "word", "menuID", 6, 2 },
};
static const sig_field_t sig_sf_122[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_123[] = {
    { "word", "update", 0, 2 },
    { "ptr", "updatePathnamePtr", 2, 4 },
    { "ptr", "rVersionPtr", 6, 4 },
};
static const sig_field_t sig_sf_124[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
    { "word", "match", 4, 2 },
};
static const sig_field_t sig_sf_125[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_126[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_127[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
    { "word", "pCount", 4, 2 },
    { "word", "directPage", 6, 2 },
    { "handle", "deskIcon", 8, 4 },
    { "handle", "nameChainH", 12, 4 },
    { "pointer", "filetypeBlock", 16, 4 },
    { "pointer", "deviceBlock", 20, 4 },
    { "handle", "masterChainH", 24, 4 },
    { "handle", "rFPListHandle", 28, 4 },
    { "word", "rFPCount", 32, 2 },
    { "long", "reserved", 34, 256 },
};
static const sig_field_t sig_sf_128[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
    { "WindowPtr", "iconWindowPtr", 4, 4 },
    { "Handle", "stringListHandle", 8, 4 },
};
static const sig_field_t sig_sf_129[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
    { "Handle", "stringListHandle", 4, 4 },
};
static const sig_field_t sig_sf_130[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
    { "word", "windowType", 4, 2 },
    { "word", "windView", 6, 2 },
    { "word", "windFST", 8, 2 },
    { "char*", "windTitle", 10, 4 },
    { "ptr", "windPath", 14, 4 },
    { "long", "reserved1", 18, 4 },
    { "long", "reserved2", 22, 4 },
};
static const sig_field_t sig_sf_131[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
    { "long", "tickCount", 4, 4 },
};
static const sig_field_t sig_sf_132[] = {
    { "word", "launchprint", 0, 2 },
    { "ptr", "pathname", 2, 4 },
};
static const sig_field_t sig_sf_133[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_134[] = {
    { "word", "menuItemID", 0, 2 },
    { "word", "modifiers", 2, 2 },
    { "word", "flags", 4, 2 },
};
static const sig_field_t sig_sf_135[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_136[] = {
    { "word", "pCount", 0, 2 },
    { "word", "votingBits", 2, 2 },
    { "word", "whichMatch", 4, 2 },
    { "word", "filetype", 6, 2 },
    { "long", "auxtype", 8, 4 },
    { "ptr", "matchFilenamePtr", 12, 4 },
    { "ptr", "createFileInfoPtr", 16, 4 },
    { "ptr", "modFileInfoPtr", 20, 4 },
    { "word", "localAccess", 24, 2 },
    { "word", "flags", 26, 2 },
    { "ptr", "optionListPtr", 28, 4 },
    { "long", "combinedEOF", 32, 4 },
};
static const sig_field_t sig_sf_137[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
    { "long", "oneDocOffset", 4, 4 },
    { "Handle", "rBundleHandle", 8, 4 },
    { "Handle", "smallIconHandle", 12, 4 },
    { "Handle", "largeIconHandle", 16, 4 },
    { "Handle", "rFInderPathHandle", 20, 4 },
};
static const sig_field_t sig_sf_138[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
    { "WindowPtr", "window", 4, 4 },
};
static const sig_field_t sig_sf_139[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_140[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_141[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_142[] = {
    { "word", "pCount", 0, 2 },
    { "word", "dragHDtoTrash", 2, 2 },
};
static const sig_field_t sig_sf_143[] = {
    { "word", "recvCount", 0, 2 },
    { "word", "finderResult", 2, 2 },
};
static const sig_field_t sig_sf_144[] = {
    { "Word", "length", 0, 2 },
    { "char", "text", 2, 255 },
};
static const sig_field_t sig_sf_145[] = {
    { "word", "length", 0, 2 },
};
static const sig_struct_t sig_structs[] = {
    { "AuxWindInfoRecord", 28, 10, sig_sf_0 },
    { "CallBackRec", 56, 14, sig_sf_1 },
    { "ChangePathRecGS", 12, 4, sig_sf_2 },
    { "ChangeVectorGSPB", 14, 5, sig_sf_3 },
    { "Change_VectorPB", 12, 4, sig_sf_4 },
    { "ConsoleOutGSPB", 4, 2, sig_sf_5 },
    { "CreateRecGS", 24, 8, sig_sf_6 },
    { "DAccessRecGS", 18, 6, sig_sf_7 },
    { "DIORecGS", 22, 7, sig_sf_8 },
    { "DInfoRecGS", 30, 12, sig_sf_9 },
    { "DRenameRecGS", 8, 3, sig_sf_10 },
    { "DeskMessageRecord", 8, 3, sig_sf_11 },
    { "DevNumRecGS", 8, 3, sig_sf_12 },
    { "DirEntryRecGS", 62, 18, sig_sf_13 },
    { "DirectionGSPB", 6, 3, sig_sf_14 },
    { "DirectionPB", 4, 2, sig_sf_15 },
    { "EOFRecGS", 8, 3, sig_sf_16 },
    { "EnvelopeRec", 16, 16, sig_sf_17 },
    { "ErrorGSPB", 4, 2, sig_sf_18 },
    { "ErrorPB", 2, 1, sig_sf_19 },
    { "ExecuteGSPB", 8, 3, sig_sf_20 },
    { "ExecutePB", 6, 2, sig_sf_21 },
    { "ExpandDevicesGSPB", 10, 3, sig_sf_22 },
    { "ExpandPathRecGS", 12, 4, sig_sf_23 },
    { "Expand_DevicesPB", 4, 1, sig_sf_24 },
    { "ExportGSPB", 8, 3, sig_sf_25 },
    { "ExportPB", 6, 2, sig_sf_26 },
    { "FSTInfoRecGS", 24, 9, sig_sf_28 },
    { "FastFileGSPB", 54, 15, sig_sf_29 },
    { "FastFilePB", 40, 15, sig_sf_30 },
    { "FileInfoRecGS", 52, 13, sig_sf_31 },
    { "FormatRecGS", 20, 7, sig_sf_32 },
    { "GSString255", 257, 2, sig_sf_33 },
    { "GSString32", 34, 2, sig_sf_34 },
    { "GetCommandGSPB", 26, 6, sig_sf_35 },
    { "GetLInfoGSPB", 34, 12, sig_sf_36 },
    { "GetLInfoPB", 32, 11, sig_sf_37 },
    { "GetLangGSPB", 4, 2, sig_sf_38 },
    { "GetMSDataOutputRec", 8, 2, sig_sf_39 },
    { "GetNameRecGS", 8, 3, sig_sf_40 },
    { "GetRefNumRecGS", 16, 7, sig_sf_41 },
    { "Get_CommandPB", 24, 5, sig_sf_42 },
    { "Get_IODevicesPB", 18, 6, sig_sf_43 },
    { "Get_LangPB", 2, 1, sig_sf_44 },
    { "Get_VarPB", 8, 2, sig_sf_45 },
    { "HSParams", 48, 15, sig_sf_46 },
    { "IORecGS", 18, 6, sig_sf_47 },
    { "Init_WildcardGSPB", 8, 3, sig_sf_48 },
    { "Init_WildcardPB", 6, 2, sig_sf_49 },
    { "InstrumentRec", 288, 4, sig_sf_50 },
    { "InterruptRecGS", 10, 4, sig_sf_51 },
    { "JudgeNameRecGS", 18, 7, sig_sf_52 },
    { "KeyPressGSPB", 8, 4, sig_sf_53 },
    { "KeyPressPB", 6, 3, sig_sf_54 },
    { "LevelRecGS", 6, 3, sig_sf_55 },
    { "MeasureRec", 6, 3, sig_sf_56 },
    { "MessageRecGS", 265, 4, sig_sf_57 },
    { "NameRecGS", 6, 2, sig_sf_58 },
    { "NewlineRecGS", 12, 5, sig_sf_59 },
    { "NextWildcardGSPB", 52, 13, sig_sf_60 },
    { "Next_WildcardPB", 4, 1, sig_sf_61 },
    { "NotifyProcRecGS", 6, 2, sig_sf_62 },
    { "OSShutDownRecGS", 4, 2, sig_sf_63 },
    { "OpenRecGS", 58, 16, sig_sf_64 },
    { "ParamList", 78, 24, sig_sf_65 },
    { "PopVariablesGSPB", 2, 1, sig_sf_66 },
    { "PositionRecGS", 8, 3, sig_sf_67 },
    { "PushVariablesGSPB", 2, 1, sig_sf_68 },
    { "QuitRecGS", 8, 3, sig_sf_69 },
    { "ReadIndexedGSPB", 14, 5, sig_sf_70 },
    { "ReadKeyGSPB", 6, 3, sig_sf_71 },
    { "ReadKeyPB", 4, 2, sig_sf_72 },
    { "ReadVariableGSPB", 12, 4, sig_sf_73 },
    { "Read_IndexedPB", 10, 3, sig_sf_74 },
    { "RedirectGSPB", 10, 4, sig_sf_75 },
    { "RedirectPB", 8, 3, sig_sf_76 },
    { "RefInfoRecGS", 14, 6, sig_sf_77 },
    { "RefNumRecGS", 4, 2, sig_sf_78 },
    { "ResultBuf255", 259, 2, sig_sf_79 },
    { "ResultBuf32", 36, 2, sig_sf_80 },
    { "SFReplyRec", 151, 5, sig_sf_81 },
    { "SeqItemRec", 8, 8, sig_sf_82 },
    { "SeqPlayRec", 22, 6, sig_sf_83 },
    { "SessionStatusRecGS", 4, 2, sig_sf_84 },
    { "SetPositionRecGS", 10, 4, sig_sf_85 },
    { "SetStopFlagGSPB", 4, 2, sig_sf_86 },
    { "Set_Stop_FlagPB", 2, 1, sig_sf_87 },
    { "StdRefNumRecGS", 6, 3, sig_sf_88 },
    { "SysPrefsRecGS", 4, 2, sig_sf_89 },
    { "TEStyleRef", 4, 1, sig_sf_90 },
    { "TETextRef", 4, 1, sig_sf_91 },
    { "UnsetVariableGSPB", 6, 2, sig_sf_92 },
    { "Unset_VariablePB", 4, 1, sig_sf_93 },
    { "VersionGSPB", 6, 2, sig_sf_94 },
    { "VersionPB", 4, 1, sig_sf_95 },
    { "VersionRecGS", 4, 2, sig_sf_96 },
    { "VolumeRecGS", 26, 9, sig_sf_97 },
    { "WavelistRec", 16, 16, sig_sf_98 },
    { "WindColor", 10, 5, sig_sf_99 },
    { "WindGlobalsRec", 56, 11, sig_sf_100 },
    { "WindParam1", 80, 25, sig_sf_101 },
    { "WindRec", 208, 11, sig_sf_102 },
    { "Write_ConsolePB", 2, 1, sig_sf_103 },
    { "div_t", 4, 2, sig_sf_104 },
    { "finderSaysBeforeCopyIn", 10, 3, sig_sf_105 },
    { "finderSaysBeforeCopyOut", 4, 2, sig_sf_106 },
    { "finderSaysBeforeOpenIn", 24, 8, sig_sf_107 },
    { "finderSaysBeforeRenameIn", 16, 5, sig_sf_108 },
    { "finderSaysBeforeRenameOut", 4, 2, sig_sf_109 },
    { "finderSaysHelloIn", 10, 4, sig_sf_110 },
    { "finderSaysKeyHitIn", 6, 3, sig_sf_111 },
    { "finderSaysMItemSelectedIn", 8, 4, sig_sf_112 },
    { "finderSaysMItemSelectedOut", 4, 2, sig_sf_113 },
    { "finderWindBlk", 1139, 16, sig_sf_114 },
    { "iconObj", 172, 31, sig_sf_115 },
    { "ldiv_t", 8, 2, sig_sf_116 },
    { "msDirectPage", 20, 13, sig_sf_117 },
    { "tellFinderAboutChangeOut", 4, 2, sig_sf_118 },
    { "tellFinderAddBundleIn", 14, 4, sig_sf_119 },
    { "tellFinderAddBundleOut", 4, 2, sig_sf_120 },
    { "tellFinderAddToExtrasOut", 8, 4, sig_sf_121 },
    { "tellFinderAreYouThereOut", 4, 2, sig_sf_122 },
    { "tellFinderCheckDatabaseIn", 10, 3, sig_sf_123 },
    { "tellFinderCheckDatabaseOut", 6, 3, sig_sf_124 },
    { "tellFinderCloseWindowOut", 4, 2, sig_sf_125 },
    { "tellFinderColorSelectionOut", 4, 2, sig_sf_126 },
    { "tellFinderGetDebugInfoOut", 290, 12, sig_sf_127 },
    { "tellFinderGetSelectedIconsOut", 12, 4, sig_sf_128 },
    { "tellFinderGetWindowIconsOut", 8, 3, sig_sf_129 },
    { "tellFinderGetWindowInfoOut", 26, 9, sig_sf_130 },
    { "tellFinderIdleHowLongOut", 8, 3, sig_sf_131 },
    { "tellFinderLaunchThisIn", 6, 2, sig_sf_132 },
    { "tellFinderLaunchThisOut", 4, 2, sig_sf_133 },
    { "tellFinderMItemSelectedIn", 6, 3, sig_sf_134 },
    { "tellFinderMItemSelectedOut", 4, 2, sig_sf_135 },
    { "tellFinderMatchFileToIconIn", 36, 12, sig_sf_136 },
    { "tellFinderMatchFileToIconOut", 24, 7, sig_sf_137 },
    { "tellFinderOpenWindowOut", 8, 3, sig_sf_138 },
    { "tellFinderRemoveFromExtrasOut", 4, 2, sig_sf_139 },
    { "tellFinderSetSelectedIconsOut", 4, 2, sig_sf_140 },
    { "tellFinderShutDownOut", 4, 2, sig_sf_141 },
    { "tellFinderSpecialPreferencesIn", 4, 2, sig_sf_142 },
    { "tellFinderSpecialPreferencesOut", 4, 2, sig_sf_143 },
    { "wString", 257, 2, sig_sf_144 },
    { "wdString", 2, 1, sig_sf_145 },
};
#define SIG_NSTRUCTS 145

/* ===== SECTION: CONSTANTS (2251) ===== */
static const sig_const_t sig_consts[] = {
    { "ADTBDataInt", 4L },
    { "ASBufferControl", 1L },
    { "ASByteRangeLock", 2L },
    { "ASCloseDesktop", 10L },
    { "ASCopyFile", 7L },
    { "ASGetComment", 11L },
    { "ASGetPrivileges", 4L },
    { "ASGetSrvrName", 13L },
    { "ASGetUserPath", 8L },
    { "ASOpenDesktop", 9L },
    { "ASSetComment", 12L },
    { "ASSetPrivileges", 5L },
    { "ASSpecialOpenFork", 3L },
    { "ASUserInfo", 6L },
    { "BUFSIZ", 1024L },
    { "BackGroundRgn", 7L },
    { "C1InputVerb", 3L },
    { "C1OutputVerb", 4L },
    { "CHAR_BIT", 8L },
    { "CHAR_MIN", 0L },
    { "CLK_TCK", 60L },
    { "CLOCKS_PER_SEC", 60L },
    { "CStringVerb", 2L },
    { "CheckForNewDeskMsg", 8L },
    { "DBLPRECISION", 1L },
    { "DBL_DIG", 15L },
    { "DBL_MANT_DIG", 53L },
    { "DBL_MAX_10_EXP", 308L },
    { "DBL_MAX_EXP", 1024L },
    { "DBL_MIN_10_EXP", -307L },
    { "DBL_MIN_EXP", -1021L },
    { "DECSTROUTLEN", 80L },
    { "DENORMALNUM", 5L },
    { "DIVBYZERO", 8L },
    { "DOWNWARD", 2L },
    { "EACCESS", 9L },
    { "EBADF", 7L },
    { "EDOM", 1L },
    { "EEXIST", 10L },
    { "EINVAL", 6L },
    { "EIO", 5L },
    { "EMFILE", 8L },
    { "ENOENT", 4L },
    { "ENOMEM", 3L },
    { "ENOSPC", 11L },
    { "EQUALTO", 2L },
    { "ERANGE", 2L },
    { "EXIT_SUCCESS", 0L },
    { "EXTPRECISION", 0L },
    { "FALSE", 0L },
    { "FILENAME_MAX", 1024L },
    { "FIXEDDECIMAL", 1L },
    { "FLOATDECIMAL", 0L },
    { "FLOATPRECISION", 2L },
    { "FLT_DIG", 6L },
    { "FLT_MANT_DIG", 24L },
    { "FLT_MAX_10_EXP", 38L },
    { "FLT_MAX_EXP", 128L },
    { "FLT_MIN_10_EXP", -37L },
    { "FLT_MIN_EXP", -125L },
    { "FLT_RADIX", 2L },
    { "FLT_ROUNDS", 1L },
    { "FOPEN_MAX", 32767L },
    { "F_DUPFD", 1L },
    { "FromDesk", 0L },
    { "GREATERTHAN", 0L },
    { "GetDeskPat", 4L },
    { "GetDesktop", 2L },
    { "GetVisDesktop", 6L },
    { "HCard2Secs", 11L },
    { "HandleVerb", 5L },
    { "IEEEDEFAULTENV", 0L },
    { "INEXACT", 16L },
    { "INFINITE", 2L },
    { "INT_MAX", 32767L },
    { "INVALID", 1L },
    { "LDBL_DIG", 15L },
    { "LDBL_MANT_DIG", 53L },
    { "LDBL_MAX_10_EXP", 308L },
    { "LDBL_MAX_EXP", 1024L },
    { "LDBL_MIN_10_EXP", -307L },
    { "LDBL_MIN_EXP", -1021L },
    { "LESSTHAN", 1L },
    { "LIST_SELECT", 2L },
    { "LIST_STRG", 1L },
    { "LONG_MAX", 2147483647L },
    { "L_tmpnam", 26L },
    { "MB_CUR_MAX", 1L },
    { "MB_LEN_MAX", 1L },
    { "NORMALNUM", 4L },
    { "NewPStringVerb", 7L },
    { "NullVerb", 0L },
    { "OPEN_MAX", 30L },
    { "OVERFLOW", 4L },
    { "O_APPEND", 16L },
    { "O_BINARY", 256L },
    { "O_CREAT", 32L },
    { "O_EXCL", 128L },
    { "O_NDELAY", 8L },
    { "O_RDONLY", 1L },
    { "O_RDWR", 4L },
    { "O_TRUNC", 64L },
    { "O_WRONLY", 2L },
    { "PStringVerb", 1L },
    { "P_DESTROY_ENABLE", 128L },
    { "P_READ_ENABLE", 1L },
    { "P_RENAME_ENABLE", 64L },
    { "P_WRITE_ENABLE", 2L },
    { "PointerVerb", 6L },
    { "ProDOS2Secs", 5L },
    { "ProDOS2TimeRec", 8L },
    { "QNAN", 1L },
    { "RAND_MAX", 32767L },
    { "SCHAR_MAX", 127L },
    { "SEEK_CUR", 1L },
    { "SEEK_END", 2L },
    { "SEEK_SET", 0L },
    { "SHRT_MAX", 32767L },
    { "SIGABRT", 1L },
    { "SIGDIGLEN", 28L },
    { "SIGFPE", 2L },
    { "SIGILL", 3L },
    { "SIGINT", 4L },
    { "SIGSEGV", 5L },
    { "SIGTERM", 6L },
    { "SNAN", 0L },
    { "SYS_OPEN", 32767L },
    { "SetDeskPat", 5L },
    { "SetDesktop", 3L },
    { "TMP_MAX", 10000L },
    { "TONEAREST", 0L },
    { "TOWARDZERO", 3L },
    { "TRUE", 1L },
    { "TimeRec2ProDOS", 9L },
    { "TimeRec2Secs", 1L },
    { "ToDesk", 1L },
    { "UNDERFLOW", 2L },
    { "UNORDERED", 3L },
    { "UPWARD", 1L },
    { "ZERONUM", 3L },
    { "_IOEOF", 128L },
    { "_IOERR", 256L },
    { "_IOFBF", 1L },
    { "_IOLBF", 4L },
    { "_IOMYBUF", 64L },
    { "_IONBF", 2L },
    { "_IOREAD", 8L },
    { "_IORW", 32L },
    { "_IOTEMPFILE", 1024L },
    { "_IOTEXT", 512L },
    { "_IOWRT", 16L },
    { "_LBUFSIZ", 255L },
    { "__control", 8L },
    { "__csym", 1L },
    { "__csymf", 2L },
    { "__digit", 1L },
    { "__hex", 64L },
    { "__lower", 4L },
    { "__octal", 4L },
    { "__print", 128L },
    { "__punctuation", 16L },
    { "__size_t__", 1L },
    { "__space", 32L },
    { "__upper", 2L },
    { "_colorTable", 15L },
    { "_sysFailMgr", 7L },
    { "aTalkIntHnd", 8L },
    { "aTalkNodeNo", 128L },
    { "abortKbd", 1L },
    { "abortMgr", 6L },
    { "absClamps", 13L },
    { "absTabs", 2L },
    { "accessErr", 78L },
    { "aceBadDP", 7426L },
    { "aceBadDest", 7431L },
    { "aceBadMethod", 7429L },
    { "aceBadSrc", 7430L },
    { "aceDataOverlap", 7432L },
    { "aceIsActive", 7425L },
    { "aceNoError", 0L },
    { "aceNoSuchParam", 7428L },
    { "aceNotActive", 7427L },
    { "aceNotImplemented", 7679L },
    { "activateEvt", 8L },
    { "activeFlag", 1L },
    { "activeMask", 256L },
    { "adbBusy", 2434L },
    { "adbDataInt", 4L },
    { "adbDisable", 11L },
    { "adbEnable", 10L },
    { "adbRBIHnd", 16L },
    { "adbSRQHnd", 17L },
    { "addMessage", 1L },
    { "alertDrawn", 128L },
    { "allocateErr", 3586L },
    { "alreadyInQueue", 898L },
    { "alreadyInitialized", 1025L },
    { "anyFamBit", 4L },
    { "anySizeBit", 16L },
    { "anyStyleBit", 8L },
    { "apFamBit", 4L },
    { "apVarBit", 8L },
    { "app1Evt", 12L },
    { "app1Mask", 4096L },
    { "app2Evt", 13L },
    { "app2Mask", 8192L },
    { "app3Evt", 14L },
    { "app3Mask", 16384L },
    { "app4Evt", 15L },
    { "app4Mask", 32768L },
    { "appleCPMFSID", 8L },
    { "appleIIPascalFSID", 4L },
    { "appleKey", 256L },
    { "appleShareFSID", 13L },
    { "appleShareNetError", 34952L },
    { "arcNoun", 96L },
    { "armSignal", 7L },
    { "askFinderAreYouThere", 32769L },
    { "askFinderIdleHowLong", 32785L },
    { "assignPartitionOwner", 6L },
    { "atItemListLength", 5L },
    { "athens", 7L },
    { "attrAddr", 2L },
    { "attrBank", 1L },
    { "attrErr", 520L },
    { "attrFixed", 16384L },
    { "attrHandle", 4096L },
    { "attrLocked", 32768L },
    { "attrNoCross", 16L },
    { "attrNoPurge", 0L },
    { "attrNoSpec", 8L },
    { "attrPage", 4L },
    { "attrPurge", 768L },
    { "attrPurge1", 256L },
    { "attrPurge2", 512L },
    { "attrPurge3", 768L },
    { "attrSystem", 8192L },
    { "autoKeyEvt", 5L },
    { "autoKeyMask", 32L },
    { "autoTrack", 8L },
    { "avanteGarde", 33L },
    { "awButtonLayout", 32L },
    { "awCString", 0L },
    { "awForceBeep", 16L },
    { "awFullColor", 1024L },
    { "awHandle", 2L },
    { "awIconIsResource", 512L },
    { "awNoDevScan", 64L },
    { "awNoDisposeRes", 128L },
    { "awPString", 1L },
    { "awPointer", 0L },
    { "awResource", 4L },
    { "awTextFullWidth", 8L },
    { "awWatchForDisk", 256L },
    { "bDraftLoop", 0L },
    { "bFAlways", 32L },
    { "bFNever", 16L },
    { "bFOwnAppl", 2L },
    { "bSpoolLoop", 128L },
    { "backupNeeded", 32L },
    { "badBlockZero", 12L },
    { "badCall", 5894L },
    { "badColorNum", 1105L },
    { "badDevNum", 3074L },
    { "badDevRefNum", 17L },
    { "badDevType", 3073L },
    { "badFileFormat", 74L },
    { "badFileRefNum", 67L },
    { "badFormat", 3086L },
    { "badGetSysIconInput", 4656L },
    { "badInputErr", 769L },
    { "badItemType", 5386L },
    { "badLPFile", 4869L },
    { "badLaserPrep", 4868L },
    { "badLoadParam", 4873L },
    { "badMode", 3075L },
    { "badOrigNameDesc", 5890L },
    { "badPBlockPtr", 5L },
    { "badPathNames", 91L },
    { "badPathSyntax", 64L },
    { "badPathname", 64L },
    { "badPictureOpcode", 4639L },
    { "badPromptDesc", 5889L },
    { "badRect", 1041L },
    { "badRectSize", 4625L },
    { "badReplyNameDesc", 5892L },
    { "badReplyPathDesc", 5893L },
    { "badReqCode", 32L },
    { "badScanLine", 1106L },
    { "badScrapType", 5648L },
    { "badStoreType", 75L },
    { "badSystemCall", 1L },
    { "badTableNum", 1104L },
    { "badTimeData", 913L },
    { "badTimeVerb", 912L },
    { "badTitle", 3079L },
    { "badVolType", 82L },
    { "baseOnlyBit", 32L },
    { "basicType", 0L },
    { "bellVector", 27L },
    { "bellVolume", 31L },
    { "black", 0L },
    { "blkNumRangeErr", 90L },
    { "blue", 15L },
    { "blueMask", 15L },
    { "boldButton", 1L },
    { "boldMask", 1L },
    { "bookman", 14L },
    { "bothDrivers", 0L },
    { "boxDownArrowSysIcon", 4L },
    { "breakVector", 28L },
    { "brkVar", 9L },
    { "brown320", 2113L },
    { "btn0State", 128L },
    { "btn1State", 64L },
    { "bttnIntrpt", 5L },
    { "bttnIntrptVI", 13L },
    { "bttnOrMove", 7L },
    { "bttnOrMoveVI", 15L },
    { "buffTooSmall", 79L },
    { "buttonItem", 10L },
    { "cAddScript2Button", 65L },
    { "cBeginXSound", 105L },
    { "cBrushDialog", 80L },
    { "cCallHS_XCMD", 68L },
    { "cCallNBA", 67L },
    { "cColorDialog", 83L },
    { "cCreatePaletteWindow", 66L },
    { "cDeleteStackItem", 30L },
    { "cDoButtonAnimation", 94L },
    { "cDoMenu", 10L },
    { "cDrawToOffScreen", 86L },
    { "cDrawToScreen", 85L },
    { "cEndDrawing", 87L },
    { "cEndXSound", 106L },
    { "cExecuteButton", 43L },
    { "cFindText", 8L },
    { "cFlush2Undo", 96L },
    { "cGetAdvancedUser", 72L },
    { "cGetButtonIcon", 33L },
    { "cGetCallerAddr", 25L },
    { "cGetCardPalette", 53L },
    { "cGetClickLoc", 42L },
    { "cGetColorCtlDefProc", 107L },
    { "cGetCurrentScore", 49L },
    { "cGetFieldText", 58L },
    { "cGetHSCursorAdr", 40L },
    { "cGetHSFont", 60L },
    { "cGetHSMode", 11L },
    { "cGetHSVersion", 12L },
    { "cGetItemHandle", 104L },
    { "cGetItemLoc", 37L },
    { "cGetItemRect", 31L },
    { "cGetItemStats", 35L },
    { "cGetNewBtnName", 89L },
    { "cGetNewExtrasMenu", 92L },
    { "cGetNumButtons", 15L },
    { "cGetNumCards", 14L },
    { "cGetNumFields", 16L },
    { "cGetNumGraphics", 17L },
    { "cGetOffScreen", 48L },
    { "cGetOtherCursors", 93L },
    { "cGetPaintVars", 103L },
    { "cGetPatterns", 57L },
    { "cGetResRefNums", 69L },
    { "cGetSelectedInfo", 56L },
    { "cGetSndStatus", 90L },
    { "cGetStackName", 7L },
    { "cGetStackPathName", 13L },
    { "cGetUndoBuffer", 52L },
    { "cHideStackItem", 26L },
    { "cHorizStrip", 78L },
    { "cIncTrans", 77L },
    { "cInitTrans", 76L },
    { "cIsMenuThere", 51L },
    { "cLaunchApplication", 36L },
    { "cLineDialog", 81L },
    { "cLoadPaintFile", 61L },
    { "cLoadStackField", 97L },
    { "cLoadText", 100L },
    { "cLockItem", 28L },
    { "cMakeTransMask", 75L },
    { "cMouseClick", 39L },
    { "cMoveNext", 4L },
    { "cMovePrev", 3L },
    { "cMoveToFirst", 1L },
    { "cMoveToID", 5L },
    { "cMoveToLast", 2L },
    { "cPassText", 41L },
    { "cPatternDialog", 82L },
    { "cPlayAnimation", 95L },
    { "cPlayDiskSound", 54L },
    { "cPlayResSound", 55L },
    { "cPlaySound", 71L },
    { "cPoint2CardItems", 22L },
    { "cPoint2CurrCard", 20L },
    { "cPoint2FirstCard", 19L },
    { "cPoint2NextCard", 21L },
    { "cPoint2NextCdItem", 23L },
    { "cPoint2StackHead", 18L },
    { "cPoint2StackItem", 24L },
    { "cPokeyFlag", 9L },
    { "cPrintStackField", 99L },
    { "cPrintText", 102L },
    { "cRedrawCard", 6L },
    { "cRedrawItem", 38L },
    { "cSaveStackField", 98L },
    { "cSaveText", 101L },
    { "cScrollField", 44L },
    { "cSetBkgdDirty", 70L },
    { "cSetBrushNum", 46L },
    { "cSetButtonIcon", 34L },
    { "cSetDirtyFlag", 64L },
    { "cSetDrawColor", 88L },
    { "cSetFieldText", 59L },
    { "cSetHSFont", 45L },
    { "cSetItemRect", 32L },
    { "cSetLineWidth", 47L },
    { "cSetMarkedCard", 91L },
    { "cSetNextTransition", 50L },
    { "cShowStackItem", 27L },
    { "cSortCards", 63L },
    { "cStartDrawing", 84L },
    { "cString", 1L },
    { "cSwapCardPos", 62L },
    { "cUnLockItem", 29L },
    { "cVertStrip", 79L },
    { "cVideoOff", 74L },
    { "cVideoOn", 73L },
    { "cacheOff", 0L },
    { "cacheOn", 1L },
    { "cairo", 11L },
    { "calcCRect", 1L },
    { "callNotSupported", 4874L },
    { "canNotBeTargetError", 4104L },
    { "cancel", 2L },
    { "cancelDefault", 64L },
    { "cannotReset", 1026L },
    { "cantSync", 2321L },
    { "cantUpdateErr", 3589L },
    { "capsLock", 1024L },
    { "centerJust", 1L },
    { "changeFlag", 2L },
    { "charFSTFSID", 9L },
    { "characterFST", 16384L },
    { "checkBox", 3L },
    { "checkItem", 11L },
    { "chicago", 65533L },
    { "clearAction", 9L },
    { "clearEdit", 5L },
    { "clearModes", 5L },
    { "clockFormat", 53L },
    { "cmNotInitialized", 4098L },
    { "cmndIncomplete", 2320L },
    { "colorDescriptor", 12L },
    { "colorMItemHilite", 65503L },
    { "colorReplace", 65503L },
    { "colorTableIsHandle", 4L },
    { "colorTableIsPtr", 0L },
    { "colorTableIsResource", 8L },
    { "colorTableScrap", 32770L },
    { "colorTitleHilite", 65503L },
    { "compileTooLarge", 3588L },
    { "controlKey", 4096L },
    { "copMgr", 5L },
    { "copyAction", 7L },
    { "copyEdit", 3L },
    { "courier", 22L },
    { "cpCloseWindow", 16384L },
    { "cpOpenWindow", 32768L },
    { "crsrUpdtHnd", 24L },
    { "ctIncludeMenuBar", 8192L },
    { "ctNoCtlNewRes", 16384L },
    { "ctUse640Colors", 32768L },
    { "ctlChangeBounds", 15L },
    { "ctlChangeTarget", 14L },
    { "ctlHandleEvent", 13L },
    { "ctlHandleTab", 17L },
    { "ctlHideCtl", 18L },
    { "ctlInVis", 128L },
    { "ctlNotifyMultiPart", 18L },
    { "ctlWinStateChange", 19L },
    { "ctlWindChangeSize", 16L },
    { "ctlYVector", 40L },
    { "cursorAction", 3L },
    { "customMenu", 16L },
    { "cutAction", 6L },
    { "cutEdit", 2L },
    { "daCallAction", 0L },
    { "daCallCDA", 32768L },
    { "daCallInit", 2L },
    { "daCallNDA", 0L },
    { "daNotFound", 1296L },
    { "daRefIsIndex", 0L },
    { "daRefIsWindPtr", 1L },
    { "damagedBitMap", 90L },
    { "darkGray320", 1911L },
    { "darkGreen320", 128L },
    { "dataForkNum", 0L },
    { "dataUnavail", 96L },
    { "dataUnavailable", 96L },
    { "dateFormat", 52L },
    { "dblClkTime", 46L },
    { "deallocateRamErr", 94L },
    { "decBsyFlag", 26L },
    { "defListFull", 104L },
    { "deleteMessage", 3L },
    { "denyReadAccess", 16L },
    { "denyWriteAccess", 32L },
    { "deskAccEvt", 10L },
    { "deskAccHnd", 18L },
    { "deskAccMask", 1024L },
    { "deskBadSelector", 1312L },
    { "deskGlobalWindow", 0L },
    { "desktopSysIcon", 0L },
    { "destModeClrToOnes", 12288L },
    { "destModeClrToZeros", 8192L },
    { "destModeCopyMask", 0L },
    { "destModeError", 4626L },
    { "destModeLeaveMask", 4096L },
    { "destModeOnesMask", 8192L },
    { "destModeZerosMask", 12288L },
    { "destroyEnable", 128L },
    { "devErr", 3136L },
    { "devNameErr", 103L },
    { "devNotAtAddr", 2435L },
    { "devNotFound", 16L },
    { "dgiProgramCounter", 0L },
    { "dirDamaged", 81L },
    { "dirError", 81L },
    { "dirFullErr", 73L },
    { "dirScroll", 16L },
    { "directoryFile", 13L },
    { "disableBuffering", 32768L },
    { "disableItem", 128L },
    { "disableMenu", 128L },
    { "disableSRQ", 112L },
    { "disarmSignal", 8L },
    { "diskSwitchErr", 46L },
    { "dispCtl", 4L },
    { "dispatcher", 14745600L },
    { "displaySelect", 2L },
    { "divByZeroErr", 4L },
    { "doEraseBuffer", 2L },
    { "doEraseRect", 1L },
    { "doKeyStroke", 4L },
    { "doRectChanged", 3L },
    { "docAddrRngErr", 2065L },
    { "dontScaleBit", 1L },
    { "dos31FSID", 3L },
    { "dos32FSID", 3L },
    { "dos33FSID", 2L },
    { "downArrow", 6L },
    { "downArrowSysIcon", 3L },
    { "downFlag", 2L },
    { "dragCtl", 7L },
    { "drawCStrVerb", 2L },
    { "drawCharVerb", 0L },
    { "drawCtl", 0L },
    { "drawTextVerb", 1L },
    { "driverEvt", 11L },
    { "driverMask", 2048L },
    { "drvrBadBlock", 45L },
    { "drvrBadCode", 33L },
    { "drvrBadCount", 44L },
    { "drvrBadParm", 34L },
    { "drvrBadReq", 32L },
    { "drvrBusy", 41L },
    { "drvrDiskSwitch", 46L },
    { "drvrIOError", 39L },
    { "drvrNoDevice", 40L },
    { "drvrNoResrc", 38L },
    { "drvrNotOpen", 35L },
    { "drvrOffLine", 47L },
    { "drvrPriorOpen", 36L },
    { "drvrWrtProt", 43L },
    { "dsp40or80", 25L },
    { "dspBckColor", 27L },
    { "dspBrdColor", 28L },
    { "dspColMono", 24L },
    { "dspTxtColor", 26L },
    { "dswCString", 4L },
    { "dswCondense", 0L },
    { "dswNoCondense", 32768L },
    { "dswNoTruncate", 0L },
    { "dswPString", 0L },
    { "dswStrIsHandle", 1L },
    { "dswStrIsPtr", 0L },
    { "dswStrIsResource", 2L },
    { "dswTruncCenter", 16384L },
    { "dswTruncLeft", 8192L },
    { "dswTruncRight", 24576L },
    { "dswWString", 8L },
    { "dtItemListLength", 8L },
    { "dualSpeed", 50L },
    { "dupFile", 3083L },
    { "dupFileName", 71L },
    { "dupMenuID", 3844L },
    { "dupPathname", 71L },
    { "dupVolume", 87L },
    { "dupVolumeErr", 87L },
    { "duplicateName", 289L },
    { "echo", 1L },
    { "editLine", 17L },
    { "eject", 2L },
    { "emBadBttnNoErr", 1541L },
    { "emBadEvtCodeErr", 1540L },
    { "emBadEvtQErr", 1665L },
    { "emBadQHndlErr", 1666L },
    { "emDupStrtUpErr", 1537L },
    { "emNoMemQueueErr", 1543L },
    { "emNotActErr", 1539L },
    { "emQSiz2LrgErr", 1542L },
    { "emResetErr", 1538L },
    { "emptyErr", 514L },
    { "enableBuffering", 0L },
    { "enableItem", 65407L },
    { "enableMenu", 65407L },
    { "enableSRQ", 80L },
    { "endOfDir", 97L },
    { "endofDirectory", 97L },
    { "eofEncountered", 76L },
    { "eofMinus", 1L },
    { "eraseVerb", 2L },
    { "errorOutput", 2L },
    { "evMgrData", 10L },
    { "eventAction", 1L },
    { "everyEvent", 65535L },
    { "exVCGDisable", 15L },
    { "exVCGEnable", 14L },
    { "extVCGHnd", 22L },
    { "extVGCInt", 1L },
    { "extendedFile", 5L },
    { "fAlert", 8192L },
    { "fAllocated", 4L },
    { "fAllowLongerSubs", 16384L },
    { "fAllowMouseText", 32768L },
    { "fBScroll", 2048L },
    { "fBlastText", 4L },
    { "fCallWindowMgr", 1L },
    { "fClearError", 65535L },
    { "fClose", 16384L },
    { "fCtlCanBeTarget", 16384L },
    { "fCtlInvis", 128L },
    { "fCtlIsMultiPart", 1024L },
    { "fCtlProcRefNotPtr", 4096L },
    { "fCtlTarget", 32768L },
    { "fCtlTellAboutSize", 2048L },
    { "fCtlTie", 8L },
    { "fCtlWantEvent", 8192L },
    { "fCtlWantEvents", 8192L },
    { "fCtlWantsEvent", 8192L },
    { "fCtlWantsEvents", 8192L },
    { "fDontDrawResult", 8L },
    { "fDontDrawTitle", 16L },
    { "fDontHiliteTitle", 32L },
    { "fDrawIconInResult", 32L },
    { "fDrawPopDownIcon", 128L },
    { "fEqualLineSpacing", 32768L },
    { "fErrBadBundle", 16903L },
    { "fErrBadInput", 16897L },
    { "fErrBusy", 16901L },
    { "fErrCancel", 16899L },
    { "fErrDimmed", 16900L },
    { "fErrFailed", 16898L },
    { "fErrNoError", 0L },
    { "fErrNotImp", 17151L },
    { "fErrNotPrudent", 16902L },
    { "fFastPortAware", 16384L },
    { "fFlex", 512L },
    { "fForceLanguage", 8192L },
    { "fGrow", 1024L },
    { "fHilited", 1L },
    { "fInWindowOnly", 4L },
    { "fInfo", 16L },
    { "fLeaveError", 0L },
    { "fListScrollBar", 4L },
    { "fListSelect", 2L },
    { "fListString", 1L },
    { "fMenuDefIsText", 4L },
    { "fMove", 128L },
    { "fNoTrackIcon", 8L },
    { "fPassThru", 4096L },
    { "fQContent", 64L },
    { "fRScroll", 4096L },
    { "fRecordDirty", 64L },
    { "fRightJustifyResult", 1L },
    { "fRightJustifyTitle", 2L },
    { "fShowInvisibles", 16384L },
    { "fSquishText", 16L },
    { "fSubTextType", 1L },
    { "fSubstituteText", 2L },
    { "fTextCanDim", 8L },
    { "fTextJust", 8L },
    { "fTitle", 32768L },
    { "fType2PopUp", 64L },
    { "fUseOpenFolders", 4L },
    { "fUseShadowing", 32768L },
    { "fVis", 32L },
    { "fZoom", 256L },
    { "fZoomed", 2L },
    { "family", 127L },
    { "fcbFullErr", 66L },
    { "fcbUnusable", 11L },
    { "femaleToolNum", 51L },
    { "ffSynth", 256L },
    { "ffSynthMode", 1L },
    { "fileBusy", 80L },
    { "fileHasBundle", 8192L },
    { "fileHasChanged", 512L },
    { "fileInfoType", 1L },
    { "fileInfoTypeGS", 17L },
    { "fileInvisible", 4L },
    { "fileIsBusy", 1024L },
    { "fileIsInited", 256L },
    { "fileIsInvisible", 16384L },
    { "fileIsLocked", 32768L },
    { "fileIsSystem", 4096L },
    { "fileNoCopy", 2048L },
    { "fileNotFound", 70L },
    { "fileOpenErr", 80L },
    { "fillVerb", 4L },
    { "finalRelNumMask", 32768L },
    { "finderItemAbout", 301L },
    { "finderItemByDate", 504L },
    { "finderItemByIcon", 501L },
    { "finderItemByKind", 506L },
    { "finderItemByName", 503L },
    { "finderItemBySize", 505L },
    { "finderItemBySmallIcon", 502L },
    { "finderItemCleanUp", 601L },
    { "finderItemCleanUpByName", 606L },
    { "finderItemClear", 254L },
    { "finderItemClose", 354L },
    { "finderItemCloseAll", 355L },
    { "finderItemColorAqua", 660L },
    { "finderItemColorBlack", 651L },
    { "finderItemColorBlue", 652L },
    { "finderItemColorBrightGreen", 661L },
    { "finderItemColorDarkGreen", 659L },
    { "finderItemColorGray1", 654L },
    { "finderItemColorOrange", 657L },
    { "finderItemColorPaleGreen", 662L },
    { "finderItemColorPeriwinkleBlue", 664L },
    { "finderItemColorPink", 658L },
    { "finderItemColorPurple", 656L },
    { "finderItemColorRed", 655L },
    { "finderItemColorWhite", 666L },
    { "finderItemColorYellow", 665L },
    { "finderItemColorYellowBrown", 653L },
    { "finderItemCopy", 252L },
    { "finderItemCut", 251L },
    { "finderItemDuplicate", 356L },
    { "finderItemEject", 554L },
    { "finderItemEmptyTrash", 602L },
    { "finderItemErase", 552L },
    { "finderItemFormat", 551L },
    { "finderItemHelp", 302L },
    { "finderItemIconInfo", 604L },
    { "finderItemNewFolder", 351L },
    { "finderItemOpen", 352L },
    { "finderItemPaste", 253L },
    { "finderItemPreferences", 603L },
    { "finderItemPrint", 353L },
    { "finderItemPutAway", 357L },
    { "finderItemSelectAll", 401L },
    { "finderItemShowClipboard", 402L },
    { "finderItemShutDown", 605L },
    { "finderItemStackWindows", 451L },
    { "finderItemUndo", 250L },
    { "finderItemValidate", 358L },
    { "finderItemVerify", 553L },
    { "finderSaysBeforeCopy", 262L },
    { "finderSaysBeforeOpen", 260L },
    { "finderSaysBeforeRename", 265L },
    { "finderSaysExtrasChosen", 264L },
    { "finderSaysGoodbye", 257L },
    { "finderSaysHello", 256L },
    { "finderSaysIdle", 263L },
    { "finderSaysKeyHit", 266L },
    { "finderSaysMItemSelected", 259L },
    { "finderSaysOpenFailed", 261L },
    { "finderSaysSelectionChanged", 258L },
    { "firmTaskErr", 775L },
    { "flashRate", 47L },
    { "flesh320", 4009L },
    { "flshBufHnd", 19L },
    { "flushADBDevBuf", 96L },
    { "flushKbd", 3L },
    { "fmBadFamNumErr", 6920L },
    { "fmBadNameErr", 6922L },
    { "fmBadParmErr", 6925L },
    { "fmBadSizeErr", 6921L },
    { "fmDupStartUpErr", 6913L },
    { "fmFamNotFndErr", 6916L },
    { "fmFontMemErr", 6918L },
    { "fmFontNtFndErr", 6917L },
    { "fmMenuErr", 6923L },
    { "fmNotActiveErr", 6915L },
    { "fmResetErr", 6914L },
    { "fmScaleSizeErr", 6924L },
    { "fmSysFontErr", 6919L },
    { "folderOwner", 128L },
    { "formatDevice", 1L },
    { "frameVerb", 0L },
    { "fstCaution", 102L },
    { "fstError", 106L },
    { "fstSpDelKey", 49L },
    { "fullJust", 2L },
    { "funcNotFoundErr", 2L },
    { "gen0off", 1L },
    { "gen10off", 1024L },
    { "gen11off", 2048L },
    { "gen12off", 4096L },
    { "gen13off", 8192L },
    { "gen14off", 16384L },
    { "gen1off", 2L },
    { "gen2off", 4L },
    { "gen3off", 8L },
    { "gen4off", 16L },
    { "gen5off", 32L },
    { "gen6off", 64L },
    { "gen7off", 128L },
    { "gen8off", 256L },
    { "gen9off", 512L },
    { "genAvail", 0L },
    { "genBusyErr", 2069L },
    { "geneva", 3L },
    { "getCDAinfo", 32768L },
    { "getCurrTimeInSecs", 6L },
    { "getDeviceIcon", 1L },
    { "getFileIcon", 0L },
    { "getInitTotal", 2L },
    { "getInitValue", 3L },
    { "getInitView", 1L },
    { "getMessage", 2L },
    { "getMiscIcon", 2L },
    { "getNDAinfo", 0L },
    { "gmhByIndex", 0L },
    { "gmhByName", 2L },
    { "gmhByType", 1L },
    { "green320", 224L },
    { "green640", 240L },
    { "greenMask", 240L },
    { "growBox", 10L },
    { "gsosActive", 7L },
    { "hAxisOnly", 1L },
    { "handleErr", 518L },
    { "handleToHandle", 7L },
    { "handleToPtr", 6L },
    { "handleToResource", 8L },
    { "hbQueueBadErr", 776L },
    { "hdiCheckTapeDrives", 512L },
    { "hdiDupDisk", 1024L },
    { "hdiEjection", 1L },
    { "hdiFormatted", 2L },
    { "hdiHandle", 16384L },
    { "hdiMarkOffline", 1L },
    { "hdiNoDelay", 2048L },
    { "hdiReportEjects", 4096L },
    { "hdiScan", 32768L },
    { "hdiUnreadable", 256L },
    { "hdiUpdate", 8192L },
    { "helvetica", 21L },
    { "helveticaNarrow", 15L },
    { "hfsFSID", 6L },
    { "hiInterruptVector", 134L },
    { "hiMouseRes", 51L },
    { "highSierraFSID", 11L },
    { "horScroll", 16L },
    { "hrtz50or60", 29L },
    { "iconItem", 18L },
    { "iconScrap", 18757L },
    { "idBadRecordErr", 4362L },
    { "idBusyErr", 4357L },
    { "idErr", 519L },
    { "idFilVersErr", 4359L },
    { "idForeignSegErr", 4363L },
    { "idNotFound", 4353L },
    { "idNotLoadFile", 4356L },
    { "idPathnameErr", 4355L },
    { "idSequenceErr", 4361L },
    { "idTagNtAvlErr", 779L },
    { "idUserIDErr", 4360L },
    { "imBadInptParam", 2817L },
    { "imIllegalChar", 2818L },
    { "imOverflow", 2819L },
    { "imStrOverflow", 2820L },
    { "inButtDwn", 1L },
    { "inButton", 2L },
    { "inCheckBox", 3L },
    { "inDesktopWindow", 65534L },
    { "inDiskWindow", 0L },
    { "inDownArrow", 6L },
    { "inEditLine", 11L },
    { "inGrow", 10L },
    { "inIconItem", 14L },
    { "inKey", 3L },
    { "inListBox", 136L },
    { "inLongStatText", 13L },
    { "inLongStatText2", 15L },
    { "inNull", 0L },
    { "inPageDown", 8L },
    { "inPageUp", 7L },
    { "inRadioButton", 4L },
    { "inStatText", 9L },
    { "inThumb", 129L },
    { "inTrashWindow", 65533L },
    { "inUpArrow", 5L },
    { "inUpdate", 6L },
    { "inUserItem", 12L },
    { "inactiveHilite", 255L },
    { "incBsyFlag", 25L },
    { "initCtl", 3L },
    { "input", 0L },
    { "instBndsErr", 6662L },
    { "intTableFull", 37L },
    { "intrptMgr", 4L },
    { "invalGenNumErr", 2067L },
    { "invalidAccess", 78L },
    { "invalidCallNum", 1L },
    { "invalidClass", 98L },
    { "invalidCtlVal", 4898L },
    { "invalidDevNum", 17L },
    { "invalidFSTID", 100L },
    { "invalidFSTop", 101L },
    { "invalidLevel", 89L },
    { "invalidOperation", 38L },
    { "invalidPcount", 4L },
    { "invalidRefNum", 67L },
    { "invalidSendRequest", 290L },
    { "invalidTag", 897L },
    { "invertVerb", 3L },
    { "ioAbort", 65509L },
    { "ioError", 39L },
    { "ipmiDevNumValid", 8L },
    { "ipmiDeviceAtTop", 1L },
    { "ipmiNotExpanded", 16L },
    { "ipmiOpenFolders", 4L },
    { "irqActive", 7L },
    { "irqAplTlkHi", 4L },
    { "irqDataReg", 1L },
    { "irqIntFlag", 0L },
    { "irqSerial1", 2L },
    { "irqSerial2", 3L },
    { "irqSndData", 8L },
    { "irqTableFull", 37L },
    { "irqVolume", 6L },
    { "isFileExtended", 32768L },
    { "iso9660FSID", 12L },
    { "italicMask", 2L },
    { "itemBold", 1L },
    { "itemDisable", 32768L },
    { "itemDisabled", 128L },
    { "itemDivider", 64L },
    { "itemItalic", 2L },
    { "itemNotFound", 5388L },
    { "itemOutline", 2048L },
    { "itemShadow", 4096L },
    { "itemUnderline", 4L },
    { "itemXOR", 32L },
    { "jcButton", 2L },
    { "jcEvent", 4L },
    { "jcGetMouse", 1L },
    { "jcTickCount", 0L },
    { "kbdInt", 128L },
    { "keyCode", 17L },
    { "keyDownEvt", 3L },
    { "keyDownMask", 8L },
    { "keyPad", 8192L },
    { "keyboardTransIIGS", 0L },
    { "keyboardTransMac", 255L },
    { "kyBdBuffer", 43L },
    { "kyBdLang", 42L },
    { "kyBdRepDel", 45L },
    { "kyBdRepSpd", 44L },
    { "kybdDisable", 1L },
    { "kybdEnable", 0L },
    { "kybdIntHnd", 15L },
    { "kybdMicHnd", 20L },
    { "lang1", 57L },
    { "lang2", 58L },
    { "lang3", 59L },
    { "lang4", 60L },
    { "lang5", 61L },
    { "lang6", 62L },
    { "lang7", 63L },
    { "lang8", 64L },
    { "langCount", 56L },
    { "lastBlock", 32768L },
    { "layout1", 66L },
    { "layout10", 75L },
    { "layout11", 76L },
    { "layout12", 77L },
    { "layout13", 78L },
    { "layout14", 79L },
    { "layout15", 80L },
    { "layout16", 81L },
    { "layout2", 67L },
    { "layout3", 68L },
    { "layout4", 69L },
    { "layout5", 70L },
    { "layout6", 71L },
    { "layout7", 72L },
    { "layout8", 73L },
    { "layout9", 74L },
    { "layoutCount", 65L },
    { "leDupStrtUpErr", 5121L },
    { "leJustCenter", 1L },
    { "leJustFill", 2L },
    { "leJustLeft", 0L },
    { "leJustRight", 65535L },
    { "leKeyIsAlpha", 4096L },
    { "leKeyIsHex", 8192L },
    { "leKeyIsNonControl", 2048L },
    { "leKeyIsNumber", 16384L },
    { "leKeyIsSpecial", 32768L },
    { "leNotActiveErr", 5123L },
    { "leResetError", 5122L },
    { "leScrapErr", 5124L },
    { "leaveScreenClean", 4L },
    { "leftFlag", 4L },
    { "leftJust", 0L },
    { "lightBlue320", 1247L },
    { "lightGray320", 3276L },
    { "lilac320", 3503L },
    { "lineNoun", 32L },
    { "lisaFSID", 7L },
    { "listRejectEvent", 7170L },
    { "listen", 128L },
    { "locSize", 16L },
    { "lockErr", 516L },
    { "lockRange", 32768L },
    { "london", 6L },
    { "longStatText", 16L },
    { "longStatText2", 22L },
    { "losAngeles", 12L },
    { "lostDev", 3077L },
    { "lostFile", 3078L },
    { "mAboutHyperStudio", 0L },
    { "mAddButton", 39L },
    { "mAddClipArt", 8L },
    { "mAddField", 41L },
    { "mAddGraphic", 40L },
    { "mAddVideo", 42L },
    { "mBack", 24L },
    { "mBackgroundColordialog", 51L },
    { "mBackgroundInfo", 35L },
    { "mBringCloser", 37L },
    { "mBrushShapedialog", 45L },
    { "mCardInfo", 34L },
    { "mChooseMsg", 1L },
    { "mClear", 16L },
    { "mCopy", 14L },
    { "mCopyCard", 20L },
    { "mCustom", 16L },
    { "mCut", 13L },
    { "mCutCard", 19L },
    { "mDeleteCard", 18L },
    { "mDisabled", 128L },
    { "mDownMask", 2L },
    { "mDrawMItem", 4L },
    { "mDrawMsg", 0L },
    { "mDrawTitle", 3L },
    { "mEditPattern", 53L },
    { "mEraseBackground", 23L },
    { "mFindText", 31L },
    { "mFirstCard", 26L },
    { "mFlipHorizontal", 21L },
    { "mFlipVertical", 22L },
    { "mGetMItemID", 5L },
    { "mHideItems", 55L },
    { "mHome", 25L },
    { "mInvis", 4L },
    { "mItemInfo", 33L },
    { "mLastCard", 29L },
    { "mLineSizedialog", 44L },
    { "mLoadBackground", 6L },
    { "mMoveToCard", 30L },
    { "mNewCard", 17L },
    { "mNewStack", 2L },
    { "mNextCard", 28L },
    { "mOpenStack", 3L },
    { "mPageSetup", 9L },
    { "mPaste", 15L },
    { "mPreferences", 1L },
    { "mPreviousCard", 27L },
    { "mPrint", 10L },
    { "mQuit", 11L },
    { "mRefHandle", 16384L },
    { "mRefResource", 32768L },
    { "mReplaceColorsdialog", 52L },
    { "mSaveBackground", 7L },
    { "mSaveStack", 4L },
    { "mSaveStackAs", 5L },
    { "mSelected", 64L },
    { "mSendFarther", 38L },
    { "mSetCurrentColor", 43L },
    { "mSetCurrentTool", 32L },
    { "mSizeMsg", 2L },
    { "mStackInfo", 36L },
    { "mStandardPaletteRestore", 54L },
    { "mTextColordialog", 50L },
    { "mTextStyledialog", 49L },
    { "mToggleDrawCentered", 48L },
    { "mToggleDrawFilled", 46L },
    { "mToggleDrawMultiple", 47L },
    { "mToggleMenubarVisibility", 56L },
    { "mUndo", 12L },
    { "mUpMask", 4L },
    { "mXor", 32L },
    { "majorRelNumMask", 32512L },
    { "makeChanges", 4L },
    { "maleToolNum", 50L },
    { "mapChanged", 2L },
    { "mapNoun", 144L },
    { "markMinus", 3L },
    { "markPlus", 2L },
    { "maskScrap", 32769L },
    { "maskSize", 8L },
    { "maxFixed", 2147483647L },
    { "maxFrac", 2147483647L },
    { "maxInt", 32767L },
    { "maxItemType", 22L },
    { "maxLongint", 2147483647L },
    { "maxUInt", 65535L },
    { "mbtMenuRefArrayLength", 5L },
    { "mcAudioLeft", 8L },
    { "mcAudioLinLMR", 11L },
    { "mcAudioLinLR", 10L },
    { "mcAudioLinR", 2L },
    { "mcAudioMinL", 12L },
    { "mcAudioMinLLinR", 14L },
    { "mcAudioMinLRinR", 13L },
    { "mcAudioMinR", 3L },
    { "mcAudioMonaural", 15L },
    { "mcAudioOff", 0L },
    { "mcAudioReverse", 6L },
    { "mcAudioRight", 1L },
    { "mcAudioRinL", 4L },
    { "mcAudioRinLMR", 7L },
    { "mcAudioRinLR", 5L },
    { "mcAudioStereo", 9L },
    { "mcBadAudio", 9734L },
    { "mcBadChannel", 9745L },
    { "mcBadSelector", 9737L },
    { "mcBadSpeed", 9730L },
    { "mcBadUnitType", 9731L },
    { "mcC5Data1Stop", 43L },
    { "mcC5Data2Stop", 47L },
    { "mcC6Data1Stop", 42L },
    { "mcC6Data2Stop", 46L },
    { "mcC7Data1Stop", 41L },
    { "mcC7Data2Stop", 45L },
    { "mcC8Data1Stop", 40L },
    { "mcC8Data2Stop", 44L },
    { "mcCBaud110", 53L },
    { "mcCBaud1200", 58L },
    { "mcCBaud134", 54L },
    { "mcCBaud150", 55L },
    { "mcCBaud1800", 59L },
    { "mcCBaud19200", 65L },
    { "mcCBaud2400", 60L },
    { "mcCBaud300", 56L },
    { "mcCBaud3600", 61L },
    { "mcCBaud4800", 62L },
    { "mcCBaud50", 51L },
    { "mcCBaud600", 57L },
    { "mcCBaud7200", 63L },
    { "mcCBaud75", 52L },
    { "mcCBaud9600", 64L },
    { "mcCBaudDflt", 50L },
    { "mcCBlankVideo", 7L },
    { "mcCDefaultCom", 8L },
    { "mcCDisplayOff", 6L },
    { "mcCDisplayOn", 5L },
    { "mcCEject", 2L },
    { "mcCIgnoreDS", 200L },
    { "mcCInit", 1L },
    { "mcCLockDev", 9L },
    { "mcCModem", 100L },
    { "mcCPrinter", 101L },
    { "mcCReportDS", 201L },
    { "mcCUnLockDev", 10L },
    { "mcCVideoOff", 4L },
    { "mcCVideoOn", 3L },
    { "mcCallNotSupported", 9747L },
    { "mcDevRtnError", 9735L },
    { "mcDiscID", 7L },
    { "mcElapsedDisc", 2L },
    { "mcElapsedTrack", 0L },
    { "mcFEject", 4L },
    { "mcFLock", 5L },
    { "mcFRecord", 2L },
    { "mcFStep", 1L },
    { "mcFTypes", 0L },
    { "mcFVDisplay", 6L },
    { "mcFVOChars", 8L },
    { "mcFVOverlay", 7L },
    { "mcFVideo", 3L },
    { "mcFVolume", 9L },
    { "mcFunnyData", 9738L },
    { "mcInChapters", 1L },
    { "mcInFrames", 2L },
    { "mcInTimes", 3L },
    { "mcInvalidParam", 9746L },
    { "mcInvalidPort", 9739L },
    { "mcItemNotThere", 9742L },
    { "mcNoResMgr", 9741L },
    { "mcNotApplic", 9729L },
    { "mcNotLoaded", 9733L },
    { "mcOnlyOnce", 9740L },
    { "mcRemainDisc", 3L },
    { "mcRemainTrack", 1L },
    { "mcSCDAudio", 2L },
    { "mcSCDLaserCD", 3L },
    { "mcSCamCorder", 5L },
    { "mcSDeviceType", 0L },
    { "mcSDisc12inch", 12L },
    { "mcSDisc3inch", 3L },
    { "mcSDisc5inch", 5L },
    { "mcSDisc8inch", 8L },
    { "mcSDiscSide", 5L },
    { "mcSDiscSize", 4L },
    { "mcSDiscType", 3L },
    { "mcSDoorClosed", 2L },
    { "mcSDoorOpen", 1L },
    { "mcSDoorStatus", 2L },
    { "mcSLaserDisc", 1L },
    { "mcSParked", 3L },
    { "mcSPlayStatus", 1L },
    { "mcSPlaying", 1L },
    { "mcSSideOne", 1L },
    { "mcSSideTwo", 2L },
    { "mcSStill", 2L },
    { "mcSUnknown", 0L },
    { "mcSVCR", 4L },
    { "mcSVolumeL", 6L },
    { "mcSVolumeR", 7L },
    { "mcS_CAV", 2L },
    { "mcS_CD", 4L },
    { "mcS_CDV", 3L },
    { "mcS_CLV", 1L },
    { "mcTimeOutErr", 9732L },
    { "mcTotalDisc", 4L },
    { "mcTotalFrames", 5L },
    { "mcTracks", 6L },
    { "mcUnImp", 9729L },
    { "mcUnRecStatus", 9736L },
    { "mcWasShutDown", 9743L },
    { "mcWasStarted", 9744L },
    { "memBit", 1L },
    { "memDisabled", 64L },
    { "memErr", 513L },
    { "memFullErr", 65408L },
    { "memMoverVector", 128L },
    { "memOnlyBit", 1L },
    { "memSelected", 128L },
    { "memoryFullErr", 84L },
    { "menuAllowCache", 8L },
    { "menuAlwaysCallMChoose", 256L },
    { "menuCacheMask", 8L },
    { "menuCustom", 16L },
    { "menuDisabled", 128L },
    { "menuItemNotFound", 3842L },
    { "menuNoStruct", 3843L },
    { "menuRefPtr", 0L },
    { "menuStarted", 3841L },
    { "menuXOR", 32L },
    { "messNotFoundErr", 273L },
    { "messageOvfl", 274L },
    { "mfsFSID", 5L },
    { "miArrayErr", 8194L },
    { "miBadFreqErr", 8201L },
    { "miClockErr", 8202L },
    { "miClockFreq", 8L },
    { "miClockValue", 7L },
    { "miClrNotePad", 14L },
    { "miConflictErr", 8203L },
    { "miDevBusy", 8322L },
    { "miDevIntHndlr", 8327L },
    { "miDevNoConnect", 8324L },
    { "miDevNotAvail", 8320L },
    { "miDevOverrun", 8323L },
    { "miDevReadErr", 8325L },
    { "miDevSlotBusy", 8321L },
    { "miDevVersion", 8326L },
    { "miDriverErr", 8200L },
    { "miDrvrAuxType", 768L },
    { "miDrvrFileType", 187L },
    { "miFlushInput", 8L },
    { "miFlushOutput", 9L },
    { "miFlushPacket", 10L },
    { "miFullBufErr", 8195L },
    { "miIgnoreSysEx", 17L },
    { "miInputChars", 1L },
    { "miLoadDrvr", 1L },
    { "miMaxInChars", 3L },
    { "miMaxOutChars", 4L },
    { "miNSVer", 258L },
    { "miNextPktLen", 0L },
    { "miNoBufErr", 8199L },
    { "miNoDevErr", 8204L },
    { "miOutOffErr", 8197L },
    { "miOutputChars", 2L },
    { "miOutputStat", 16L },
    { "miPacketErr", 8193L },
    { "miPlayAddr", 6L },
    { "miRecordAddr", 5L },
    { "miSTVer", 515L },
    { "miSelectDrvr", 0L },
    { "miSetClock", 0L },
    { "miSetDelay", 15L },
    { "miSetErrVec", 1L },
    { "miSetFreq", 3L },
    { "miSetInBuf", 2L },
    { "miSetInMode", 12L },
    { "miSetOutBuf", 3L },
    { "miSetOutMode", 13L },
    { "miSetRTVec", 0L },
    { "miStartClock", 1L },
    { "miStartInput", 4L },
    { "miStartOutput", 5L },
    { "miStartUpErr", 8192L },
    { "miStopClock", 2L },
    { "miStopInput", 6L },
    { "miStopOutput", 7L },
    { "miToolNum", 32L },
    { "miToolsErr", 8196L },
    { "miUnloadDrvr", 2L },
    { "miWaitOutput", 11L },
    { "midiInterruptVector", 135L },
    { "minFixed", 2147483648L },
    { "minFrac", 2147483648L },
    { "minInt", 32768L },
    { "minItemType", 10L },
    { "minLongint", 2147483648L },
    { "minorRelNumMask", 255L },
    { "missingDriver", 4865L },
    { "mode320", 0L },
    { "mode640", 128L },
    { "modeBIC", 3L },
    { "modeCopy", 0L },
    { "modeForeBIC", 7L },
    { "modeForeCopy", 4L },
    { "modeForeOR", 5L },
    { "modeForeXOR", 6L },
    { "modeNOT", 32768L },
    { "modeOR", 1L },
    { "modeXOR", 2L },
    { "monaco", 4L },
    { "mouseClamps", 12L },
    { "mouseDownEvt", 1L },
    { "mouseIntHnd", 13L },
    { "mouseOff", 0L },
    { "mouseOffVI", 8L },
    { "mouseSlot", 11L },
    { "mouseUpEvt", 2L },
    { "moveCtl", 11L },
    { "moveIntrpt", 3L },
    { "moveIntrptVI", 11L },
    { "msAlreadyStarted", 8961L },
    { "msBadPortNum", 8968L },
    { "msDOSFSID", 10L },
    { "msDevBusy", 9090L },
    { "msDevIntHndlr", 9095L },
    { "msDevNoConnect", 9092L },
    { "msDevNotAvail", 9088L },
    { "msDevOverrun", 9091L },
    { "msDevReadErr", 9093L },
    { "msDevSlotBusy", 9089L },
    { "msDevVersion", 9094L },
    { "msDriverAlreadySet", 8977L },
    { "msDriverNotStarted", 8976L },
    { "msGenInUse", 8967L },
    { "msMessageError", 8974L },
    { "msMsgQueueFull", 8971L },
    { "msNoDPMem", 8963L },
    { "msNoMemBlock", 8964L },
    { "msNoMiscTool", 8965L },
    { "msNoSoundTool", 8966L },
    { "msNotStarted", 8962L },
    { "msOutputBufFull", 8975L },
    { "msOutputDisabled", 8973L },
    { "msParamRangeErr", 8970L },
    { "msPortBusy", 8969L },
    { "msRecBufFull", 8972L },
    { "msgPtrVctr", 44L },
    { "msgPtrVector", 44L },
    { "mstrIRQNotAssgnErr", 2071L },
    { "mtItemRefArrayLength", 5L },
    { "mvEscape", 2L },
    { "mvReturn", 1L },
    { "mwDeskAcc", 16L },
    { "mwIBeam", 8L },
    { "mwMenuKey", 4L },
    { "mwMenuSelect", 2L },
    { "mwMovable", 32768L },
    { "mwNoScrapForLE", 1L },
    { "mwUpdateAll", 16384L },
    { "nameTooLong", 275L },
    { "networkError", 136L },
    { "newCenturySchoolbook", 34L },
    { "newItemFailed", 5387L },
    { "newValue", 9L },
    { "newYork", 2L },
    { "noCommandErr", 6657L },
    { "noConstraint", 0L },
    { "noCtlError", 4100L },
    { "noCtlInList", 4099L },
    { "noCtlTargetError", 4102L },
    { "noCtlToBeTargetError", 4107L },
    { "noDOCFndErr", 2064L },
    { "noDevConnect", 40L },
    { "noDevParamErr", 770L },
    { "noDevice", 3081L },
    { "noDisplay", 0L },
    { "noEcho", 0L },
    { "noError", 0L },
    { "noFile", 3082L },
    { "noFrontWindowError", 4108L },
    { "noHilite", 0L },
    { "noNoteErr", 6660L },
    { "noPart", 0L },
    { "noPrintRecord", 4867L },
    { "noResourceMgr", 16L },
    { "noRoom", 3080L },
    { "noRoomErr", 6658L },
    { "noRoomMidiErr", 6656L },
    { "noSAppInitErr", 2066L },
    { "noSelect", 1L },
    { "noSigTaskErr", 772L },
    { "noStartErr", 6661L },
    { "noSuchIDError", 4105L },
    { "noSuperCtlError", 4101L },
    { "noTabs", 0L },
    { "noUnderMItem", 65471L },
    { "notBIC", 32771L },
    { "notBaseBit", 32L },
    { "notBlkDevErr", 88L },
    { "notBlockDev", 88L },
    { "notClosed", 3084L },
    { "notCopy", 32768L },
    { "notDiskBit", 32L },
    { "notEmptyErr", 515L },
    { "notEqualChunkiness", 1056L },
    { "notExecSysFile", 92L },
    { "notForeBIC", 32775L },
    { "notForeCOPY", 32772L },
    { "notForeOR", 32773L },
    { "notForeXOR", 32774L },
    { "notFoundBit", 32768L },
    { "notImplemented", 1279L },
    { "notInList", 896L },
    { "notInitialized", 1027L },
    { "notModalDialog", 5389L },
    { "notOR", 32769L },
    { "notOpen", 3085L },
    { "notSameVolErr", 91L },
    { "notSuperCtlError", 4103L },
    { "notSysWindow", 1297L },
    { "notSystemFile", 92L },
    { "notXOR", 32770L },
    { "noteSynth", 512L },
    { "noteSynthMode", 2L },
    { "nsAlreadyInit", 6401L },
    { "nsBadGenNum", 6434L },
    { "nsGenAlreadyOn", 6436L },
    { "nsNotAvail", 6433L },
    { "nsNotInit", 6435L },
    { "nsSndNotInit", 6402L },
    { "nsWrongVer", 6663L },
    { "nullEvt", 0L },
    { "oSecDisable", 7L },
    { "oSecEnable", 6L },
    { "offline", 4L },
    { "ok", 1L },
    { "okDefault", 0L },
    { "onDesktop", 1L },
    { "onStack", 32768L },
    { "oneSecHnd", 21L },
    { "oneSecInt", 16L },
    { "openIcon", 2L },
    { "openResAsAllowed", 8L },
    { "optionKey", 2048L },
    { "optionalCloseAction", 11L },
    { "orange320", 3952L },
    { "osUnavailable", 93L },
    { "osUnsupported", 93L },
    { "osVector", 43L },
    { "osVersionErr", 17L },
    { "otherIntHnd", 23L },
    { "outOfMem", 84L },
    { "outOfRange", 77L },
    { "outlineMask", 8L },
    { "output", 1L },
    { "ovalNoun", 80L },
    { "p1AddLine", 3L },
    { "p1Baud", 6L },
    { "p1Buffer", 5L },
    { "p1DCDHndShk", 9L },
    { "p1DSRHndShk", 10L },
    { "p1DelLine", 2L },
    { "p1DtStpBits", 7L },
    { "p1Echo", 4L },
    { "p1LineLnth", 1L },
    { "p1Parity", 8L },
    { "p1PrntModem", 0L },
    { "p1XnfHndShk", 11L },
    { "p2AddLine", 15L },
    { "p2Baud", 18L },
    { "p2Buffer", 17L },
    { "p2DCDHndShk", 21L },
    { "p2DSRHndShk", 22L },
    { "p2DelLine", 14L },
    { "p2DtStpBits", 19L },
    { "p2Echo", 16L },
    { "p2LineLnth", 13L },
    { "p2Parity", 20L },
    { "p2PrntModem", 12L },
    { "p2XnfHndShk", 23L },
    { "padlockSysIcon", 1L },
    { "pageDown", 8L },
    { "pageUp", 7L },
    { "paintVerb", 1L },
    { "palatino", 16L },
    { "papConnNotOpen", 4870L },
    { "papReadWriteErr", 4871L },
    { "paramLenErr", 3585L },
    { "paramRangeErr", 83L },
    { "parserToolNum", 52L },
    { "pascalRegion", 4L },
    { "pascalType", 1L },
    { "pasteAction", 8L },
    { "pasteEdit", 4L },
    { "pathNotFound", 68L },
    { "patsize", 32L },
    { "pdosActiveErr", 6L },
    { "pdosBlk0Err", 12L },
    { "pdosBusyErr", 7L },
    { "pdosFCBErr", 11L },
    { "pdosIntShdwErr", 13L },
    { "pdosUnClmdIntErr", 1L },
    { "pdosVCBErr", 10L },
    { "periwinkleBlue320", 1935L },
    { "picArcRot", 20L },
    { "picBGColor", 15L },
    { "picBitsRect", 144L },
    { "picBitsRgn", 145L },
    { "picBkPat", 2L },
    { "picChExtra", 18L },
    { "picClipRgn", 1L },
    { "picDHText", 41L },
    { "picDVDHText", 43L },
    { "picDVText", 42L },
    { "picEnd", 255L },
    { "picFGColor", 14L },
    { "picFillPat", 10L },
    { "picFontFlags", 21L },
    { "picItem", 19L },
    { "picLine", 32L },
    { "picLineFrom", 33L },
    { "picLongComment", 161L },
    { "picLongText", 40L },
    { "picNop", 0L },
    { "picOrigin", 12L },
    { "picOvSize", 11L },
    { "picPBitsRect", 152L },
    { "picPBitsRgn", 153L },
    { "picPnMask", 19L },
    { "picPnMode", 8L },
    { "picPnPat", 9L },
    { "picPnSize", 7L },
    { "picScrap", 1L },
    { "picShortComment", 160L },
    { "picShortL", 34L },
    { "picShortLFrom", 35L },
    { "picShortLine", 34L },
    { "picSpExtra", 6L },
    { "picThePat", 10L },
    { "picTxFace", 4L },
    { "picTxFont", 3L },
    { "picTxMode", 5L },
    { "picTxRatio", 16L },
    { "picTxSize", 13L },
    { "picVersion", 17L },
    { "plainMask", 0L },
    { "pnStateSize", 50L },
    { "pntrConFailed", 4872L },
    { "polyAlreadyOpen", 1088L },
    { "polyNotOpen", 1089L },
    { "polyNoun", 112L },
    { "polyTooBig", 1090L },
    { "portDriver", 2L },
    { "portNotOn", 4866L },
    { "portSize", 170L },
    { "posCtl", 5L },
    { "positionRangeErr", 77L },
    { "prAbort", 128L },
    { "prBlackWhite", 1L },
    { "prColor", 2L },
    { "prEpson", 4L },
    { "prImageWriter", 1L },
    { "prImageWriterLQ", 2L },
    { "prLandscape", 1L },
    { "prLaserWriter", 3L },
    { "prPortrait", 0L },
    { "printerDriver", 1L },
    { "proDOSFSID", 1L },
    { "proDOSVctr", 42L },
    { "proDOSVector", 42L },
    { "ptrConnFailed", 4872L },
    { "ptrToHandle", 4L },
    { "ptrToPtr", 3L },
    { "ptrToResource", 5L },
    { "purgeBit", 16L },
    { "purgeErr", 517L },
    { "purple320", 1836L },
    { "qSecDisable", 5L },
    { "qSecEnable", 4L },
    { "qSecIntHnd", 14L },
    { "quartSecInt", 32L },
    { "queueDmgdErr", 773L },
    { "rAlertString", 32789L },
    { "rBundle", 32811L },
    { "rC1InputString", 32773L },
    { "rC1OutputString", 32803L },
    { "rCDEVCode", 32792L },
    { "rCDEVFlags", 32793L },
    { "rCString", 32797L },
    { "rCodeResource", 32791L },
    { "rComment", 32810L },
    { "rControlList", 32771L },
    { "rControlTemplate", 32772L },
    { "rCtlColorTbl", 32781L },
    { "rCtlDefProc", 32780L },
    { "rCursor", 32807L },
    { "rErrorString", 32800L },
    { "rFSequence", 32806L },
    { "rFileType", 32795L },
    { "rFinderPath", 32812L },
    { "rFont", 49155L },
    { "rIcon", 32769L },
    { "rItemStruct", 32808L },
    { "rKTransTable", 32801L },
    { "rListRef", 32796L },
    { "rMenu", 32777L },
    { "rMenuBar", 32776L },
    { "rMenuItem", 32778L },
    { "rPString", 32774L },
    { "rPaletteWindow", 32813L },
    { "rPatternList", 32815L },
    { "rPicture", 32770L },
    { "rPrintRecord", 49154L },
    { "rRectList", 49153L },
    { "rRectNoun", 64L },
    { "rResName", 32788L },
    { "rSoundSample", 32804L },
    { "rStringList", 32775L },
    { "rStyleBlock", 32786L },
    { "rTERuler", 32805L },
    { "rTaggedStrings", 32814L },
    { "rText", 32790L },
    { "rTextBlock", 32785L },
    { "rTextForLETextBox2", 32779L },
    { "rToolStartup", 32787L },
    { "rTwoRects", 32794L },
    { "rVersion", 32809L },
    { "rWString", 32802L },
    { "rWindColor", 32784L },
    { "rWindParam1", 32782L },
    { "rWindParam2", 32783L },
    { "rXCMD", 32798L },
    { "rXFCN", 32799L },
    { "radioButton", 4L },
    { "radioItem", 12L },
    { "ramBased", 2L },
    { "rdMaxRam", 55L },
    { "rdMinRam", 54L },
    { "readADBError", 12L },
    { "readAvailCharSet", 14L },
    { "readAvailLayout", 15L },
    { "readConfig", 11L },
    { "readEnable", 1L },
    { "readEnableAllowWrite", 0L },
    { "readMicroMem", 9L },
    { "readModes", 10L },
    { "readVersionNum", 13L },
    { "readWriteEnable", 3L },
    { "realOnlyBit", 2L },
    { "recSize", 12L },
    { "rectNoun", 48L },
    { "red320", 3328L },
    { "red640", 3840L },
    { "redMask", 3840L },
    { "refIsHandle", 1L },
    { "refIsNewHandle", 3L },
    { "refIsPointer", 0L },
    { "refIsResource", 2L },
    { "relativeToEOF", 16384L },
    { "renameEnable", 64L },
    { "reqNotAccepted", 288L },
    { "requestReadAccess", 1L },
    { "requestWriteAccess", 2L },
    { "resAbsLoad", 1024L },
    { "resAddErr", 113L },
    { "resBadAppID", 7688L },
    { "resBadFormat", 7682L },
    { "resBadNameVers", 7697L },
    { "resChanged", 32L },
    { "resConverter", 2048L },
    { "resDiffConverter", 7693L },
    { "resDiskFull", 7694L },
    { "resDupID", 7685L },
    { "resDupStartUp", 7698L },
    { "resExistsErr", 112L },
    { "resFileNotFound", 7687L },
    { "resForkNotFound", 99L },
    { "resForkUsed", 7681L },
    { "resHasChanged", 7692L },
    { "resIndexRange", 7690L },
    { "resInvalidShutDown", 7695L },
    { "resInvalidTypeOrID", 7699L },
    { "resLogApp", 0L },
    { "resLogIn", 1L },
    { "resLogOut", 0L },
    { "resLogSys", 2L },
    { "resMemAttr", 49948L },
    { "resMode320Mask", 2L },
    { "resMode640DMask", 1L },
    { "resMode640PMask", 0L },
    { "resNameNotFound", 7696L },
    { "resNameOffset", 65536L },
    { "resNameVersion", 1L },
    { "resNoConverter", 7683L },
    { "resNoCurFile", 7684L },
    { "resNoUniqueID", 7689L },
    { "resNotFound", 7686L },
    { "resPreLoad", 64L },
    { "resProtected", 128L },
    { "resSysIsOpen", 7691L },
    { "resetADB", 64L },
    { "resetDevice", 0L },
    { "resetKbd", 2L },
    { "resetSys", 16L },
    { "resourceForkNum", 1L },
    { "resourceRefScrap", 32771L },
    { "resourceToResource", 9L },
    { "restartable", 16384L },
    { "rgnAlreadyOpen", 1072L },
    { "rgnFull", 1075L },
    { "rgnNotOpen", 1073L },
    { "rgnNoun", 128L },
    { "rgnScanOverflow", 1074L },
    { "rightFlag", 8L },
    { "rightJust", 65535L },
    { "ringBuffOFlo", 3087L },
    { "romMap", 4L },
    { "runAction", 2L },
    { "sampledSoundScrap", 2L },
    { "sanFrancisco", 8L },
    { "sapling", 2L },
    { "sbAlertCaution", 84L },
    { "sbAlertNote", 83L },
    { "sbAlertStage0", 0L },
    { "sbAlertStage1", 1L },
    { "sbAlertStage2", 2L },
    { "sbAlertStage3", 3L },
    { "sbAlertStop", 82L },
    { "sbAlertWindow", 80L },
    { "sbBadDisk", 51L },
    { "sbBadInputValue", 9L },
    { "sbBadKeypress", 8L },
    { "sbDefer", 16384L },
    { "sbDiskEjected", 20L },
    { "sbDiskInserted", 19L },
    { "sbDiskRequest", 48L },
    { "sbEmptyTrash", 67L },
    { "sbErrorWindowBase", 3584L },
    { "sbErrorWindowOther", 3839L },
    { "sbFillTrash", 66L },
    { "sbGSOStoP8", 17L },
    { "sbInputFieldFull", 10L },
    { "sbKeyClick", 52L },
    { "sbOperationComplete", 5L },
    { "sbOperationFailed", 12L },
    { "sbOperationImpossible", 11L },
    { "sbOutsideWindow", 4L },
    { "sbP8toGSOS", 18L },
    { "sbReturnKey", 53L },
    { "sbScreenBlanking", 96L },
    { "sbScreenUnblanking", 97L },
    { "sbSilence", 32768L },
    { "sbSpaceKey", 54L },
    { "sbSystemRestart", 50L },
    { "sbSystemShutdown", 21L },
    { "sbSystemStartup", 49L },
    { "sbWhooshClosed", 65L },
    { "sbWhooshOpen", 64L },
    { "sbYouHaveMail", 256L },
    { "scLnDisable", 13L },
    { "scLnEnable", 12L },
    { "scLnIntHnd", 10L },
    { "scanLineInt", 2L },
    { "scbColorMode", 128L },
    { "scbFill", 32L },
    { "scbInterrupt", 64L },
    { "scbReserved", 16L },
    { "sccIntFlag", 14L },
    { "sccIntHnd", 9L },
    { "screenReserved", 1040L },
    { "scrollBarItem", 13L },
    { "scrollLineDown", 5L },
    { "scrollLineUp", 4L },
    { "scrollPageDown", 7L },
    { "scrollPageUp", 6L },
    { "scrollThumb", 8L },
    { "secs2HCard", 10L },
    { "secs2ProDOS", 4L },
    { "secs2Text", 2L },
    { "secs2TimeRec", 0L },
    { "seeFiles", 2L },
    { "seeFolders", 1L },
    { "seedling", 1L },
    { "selectOnlyOne", 2L },
    { "selectedIcon", 1L },
    { "sendToAll", 0L },
    { "sendToName", 1L },
    { "sendToUserID", 2L },
    { "setConfig", 6L },
    { "setConfigParameters", 3L },
    { "setCurrTimeInSecs", 7L },
    { "setFormatOptions", 5L },
    { "setModes", 4L },
    { "setParams", 10L },
    { "setPartitionMap", 9L },
    { "setWaitStatus", 4L },
    { "sfDisplayGrey", 8192L },
    { "sfFileTypeEntriesLength", 5L },
    { "sfMatchAuxType", 16384L },
    { "sfMatchFileType", 32768L },
    { "sfNotStarted", 6143L },
    { "sfWildAuxType", 32768L },
    { "sfWildFileType", 16384L },
    { "shadowMask", 16L },
    { "shareApplication", 64L },
    { "shaston", 65534L },
    { "shdwInterruptErr", 13L },
    { "shftCpsLCas", 48L },
    { "shiftKey", 512L },
    { "simpBRound", 1L },
    { "simpDropSquare", 3L },
    { "simpRound", 0L },
    { "simpSquare", 2L },
    { "simpleButton", 2L },
    { "singleHandle", 1L },
    { "singlePtr", 0L },
    { "singleResource", 2L },
    { "slotArbiterVector", 130L },
    { "slt1intExt", 33L },
    { "slt2intExt", 34L },
    { "slt3intExt", 35L },
    { "slt4intExt", 36L },
    { "slt5intExt", 37L },
    { "slt6intExt", 38L },
    { "slt7intExt", 39L },
    { "smDisableInc", 36L },
    { "smGcbAddrTable", 32L },
    { "smGenTable", 28L },
    { "smOscTable", 24L },
    { "smReadNext", 16L },
    { "smReadRam", 8L },
    { "smReadRegister", 0L },
    { "smWriteNext", 20L },
    { "smWriteRam", 12L },
    { "smWriteRegister", 4L },
    { "sndAlreadyStrtErr", 2072L },
    { "sndIntHnd", 11L },
    { "soundWrongVer", 6437L },
    { "speechToolNum", 53L },
    { "srqGetrSoundSample", 4L },
    { "srqGoAway", 3L },
    { "srqListFull", 2436L },
    { "srqOpenOrPrint", 16L },
    { "srqPlayrSoundSample", 6L },
    { "srqQuit", 17L },
    { "srqSynchronize", 5L },
    { "stackEntry", 14745776L },
    { "stackOverflow", 95L },
    { "standardFile", 1L },
    { "standardMenu", 65519L },
    { "startPlus", 0L },
    { "startUpAlreadyMade", 4897L },
    { "startedErr", 6659L },
    { "startupSlt", 40L },
    { "statText", 15L },
    { "stdTabs", 1L },
    { "stepVector", 30L },
    { "stopAfterOne", 32768L },
    { "stupVolMntErr", 256L },
    { "styleDescriptor", 3L },
    { "supListFull", 105L },
    { "switchEvt", 9L },
    { "switchMask", 512L },
    { "symbol", 23L },
    { "synch", 7L },
    { "synthModeErr", 2068L },
    { "sysClickAction", 10L },
    { "sysFileID", 1L },
    { "sysSpeed", 32L },
    { "sysSpeedVector", 129L },
    { "sysStrtMtErr", 256L },
    { "sysTool", 0L },
    { "systemFont0", 0L },
    { "systemFont1", 1L },
    { "systemMap", 1L },
    { "systemSaysBeep", 1L },
    { "systemSaysDeskShutDown", 1283L },
    { "systemSaysDeskStartUp", 1282L },
    { "systemSaysDoClipboard", 12L },
    { "systemSaysEjectingDev", 14L },
    { "systemSaysFixedAppleMenu", 1310L },
    { "systemSaysForceUndim", 13L },
    { "systemSaysGetSysIcon", 4609L },
    { "systemSaysMenuKey", 3841L },
    { "systemSaysNewDeskMsg", 8L },
    { "systemSaysUnknownDisk", 2L },
    { "table320", 50L },
    { "table640", 50L },
    { "taliesin", 24L },
    { "talk", 192L },
    { "taskInstlErr", 771L },
    { "taskMaskErr", 3587L },
    { "taskNtFdErr", 774L },
    { "teAlreadyStarted", 8705L },
    { "teBufferOverflow", 8712L },
    { "teCenterTab", 1L },
    { "teCtlColorIsHandle", 4L },
    { "teCtlColorIsPtr", 0L },
    { "teCtlColorIsResource", 8L },
    { "teCtlStyleIsHandle", 1L },
    { "teCtlStyleIsPtr", 0L },
    { "teCtlStyleIsResource", 2L },
    { "teDataIsC1Input", 2L },
    { "teDataIsC1Output", 3L },
    { "teDataIsCString", 1L },
    { "teDataIsPString", 0L },
    { "teDataIsTextBlock", 5L },
    { "teDataIsTextBox2", 4L },
    { "teDecimalTab", 3L },
    { "teDontDraw", 16384L },
    { "teEqualLineSpacing", 32768L },
    { "teInvalidCall", 8714L },
    { "teInvalidDescriptor", 8708L },
    { "teInvalidFlag", 8709L },
    { "teInvalidHandle", 8707L },
    { "teInvalidLine", 8713L },
    { "teInvalidPCount", 8710L },
    { "teInvalidParameter", 8715L },
    { "teInvalidRect", 8711L },
    { "teInvalidTextBox2", 8716L },
    { "teInvalidVerb", 8708L },
    { "teInvis", 16384L },
    { "teLeftTab", 0L },
    { "teNeedsTools", 8717L },
    { "teNotStarted", 8706L },
    { "teRefIsHandle", 1L },
    { "teRefIsNewHandle", 3L },
    { "teRefIsPtr", 0L },
    { "teRefIsResource", 2L },
    { "teReplaceAttributes", 2L },
    { "teReplaceBackColor", 8L },
    { "teReplaceFont", 64L },
    { "teReplaceForeColor", 16L },
    { "teReplaceSize", 32L },
    { "teReplaceUserField", 4L },
    { "teRightTab", 2L },
    { "teScrollAbsCenter", 1L },
    { "teScrollAbsTop", 0L },
    { "teScrollAbsUnit", 4L },
    { "teScrollLineCenter", 3L },
    { "teScrollLineTop", 2L },
    { "teScrollRelUnit", 5L },
    { "teShowInvisibles", 16384L },
    { "teStyleScrap", 100L },
    { "teSwitchAttributes", 1L },
    { "teTextIsHandle", 8L },
    { "teTextIsNewHandle", 24L },
    { "teTextIsPtr", 0L },
    { "teTextIsResource", 16L },
    { "teUseAttributes", 1L },
    { "teUseBackColor", 4L },
    { "teUseFont", 32L },
    { "teUseForeColor", 8L },
    { "teUseSize", 16L },
    { "teUseUserData", 2L },
    { "tellFinderAboutChange", 32780L },
    { "tellFinderAddBundle", 32779L },
    { "tellFinderAddToExtras", 32783L },
    { "tellFinderAreYouThere", 32769L },
    { "tellFinderCheckDatabase", 32781L },
    { "tellFinderCloseWindow", 32771L },
    { "tellFinderColorSelection", 32782L },
    { "tellFinderGetDebugInfo", 32768L },
    { "tellFinderGetSelectedIcons", 32772L },
    { "tellFinderGetWindowIcons", 32786L },
    { "tellFinderGetWindowInfo", 32787L },
    { "tellFinderIdleHowLong", 32785L },
    { "tellFinderLaunchThis", 32774L },
    { "tellFinderMItemSelected", 32776L },
    { "tellFinderMatchFileToIcon", 32778L },
    { "tellFinderOpenWindow", 32770L },
    { "tellFinderRemoveFromExtras", 32788L },
    { "tellFinderSetSelectedIcons", 32773L },
    { "tellFinderShutDown", 32775L },
    { "tellFinderSpecialPreferences", 32789L },
    { "testCtl", 2L },
    { "textScrap", 0L },
    { "theToolsLength", 16L },
    { "thumb", 129L },
    { "thumbCtl", 6L },
    { "tickCnt", 5L },
    { "times", 20L },
    { "titleIsHandle", 1L },
    { "titleIsPtr", 0L },
    { "titleIsResource", 2L },
    { "tlBadRecFlag", 259L },
    { "tlCantLoad", 260L },
    { "tooFewParmsError", 4106L },
    { "tooManyFilesOpen", 66L },
    { "toolLoc1", 0L },
    { "toolLoc2", 1L },
    { "toolNotFoundErr", 1L },
    { "toolVersionErr", 272L },
    { "toronto", 9L },
    { "traceVector", 29L },
    { "transParnt", 1L },
    { "transParntVI", 9L },
    { "transmit2ADBBytes", 128L },
    { "transmitADBBytes", 71L },
    { "transparent", 1L },
    { "transparentVI", 9L },
    { "tree", 3L },
    { "tsNumber", 4L },
    { "txtDspLang", 41L },
    { "type2", 64L },
    { "ucFST", 32768L },
    { "unCnctdDevErr", 777L },
    { "unDefHW", 3076L },
    { "unclaimedIntErr", 1L },
    { "unclaimedSndIntErr", 2303L },
    { "underMItem", 64L },
    { "underlineMask", 4L },
    { "undoAction", 5L },
    { "undoEdit", 1L },
    { "unknownGroup", 127L },
    { "unknownUser", 126L },
    { "unknownVol", 82L },
    { "unrealBit", 2L },
    { "upArrow", 5L },
    { "upArrowSysIcon", 2L },
    { "upFlag", 1L },
    { "updateEvt", 6L },
    { "updateMask", 64L },
    { "userCtlItem", 14L },
    { "userCtlItem2", 21L },
    { "userItem", 20L },
    { "userTool", 32768L },
    { "userVolume", 30L },
    { "usrTLoc1", 2L },
    { "usrTLoc2", 3L },
    { "uwBackground", 32768L },
    { "uwGSOSnotAvail", 16384L },
    { "vAxisOnly", 2L },
    { "vbInt", 64L },
    { "vblDisable", 3L },
    { "vblEnable", 2L },
    { "vblIntHnd", 12L },
    { "vcbFullErr", 85L },
    { "vcbUnusable", 10L },
    { "vdActiveVideo", 0L },
    { "vdAdjDec", 81L },
    { "vdAdjInc", 80L },
    { "vdAdjSave", 82L },
    { "vdAdjSideEffect", 7L },
    { "vdAlreadyStarted", 8465L },
    { "vdAux", 0L },
    { "vdAvail", 1L },
    { "vdClearLineInt", 205L },
    { "vdClearVBLInt", 204L },
    { "vdDisable", 0L },
    { "vdDisplayField", 206L },
    { "vdDualOut", 19L },
    { "vdEnable", 1L },
    { "vdExternal", 0L },
    { "vdFalse", 0L },
    { "vdField0", 0L },
    { "vdField1", 1L },
    { "vdFrameGrabber", 2L },
    { "vdGGBus", 18L },
    { "vdGenlock", 50L },
    { "vdGenlocked", 52L },
    { "vdGraphics", 1L },
    { "vdInBrightAdj", 12L },
    { "vdInContrastAdj", 11L },
    { "vdInHueAdj", 9L },
    { "vdInSatAdj", 10L },
    { "vdInVStandards", 3L },
    { "vdInterlace", 48L },
    { "vdInterlaceMode", 203L },
    { "vdInvalidParam", 8467L },
    { "vdInvalidSelector", 8466L },
    { "vdKColorEnable", 100L },
    { "vdKeyColorBits", 8L },
    { "vdKeyDissLevels", 5L },
    { "vdKeyEnhDiss", 16L },
    { "vdLineIntRequest", 208L },
    { "vdLineInterrupt", 17L },
    { "vdMain", 16L },
    { "vdMainPageLin", 200L },
    { "vdNKeyDissLevels", 6L },
    { "vdNTSC", 1L },
    { "vdNil", 0L },
    { "vdNo", 0L },
    { "vdNoVideoDevice", 8464L },
    { "vdNone", 0L },
    { "vdNotAvail", 0L },
    { "vdOff", 0L },
    { "vdOn", 1L },
    { "vdOutChromaFltr", 14L },
    { "vdOutExtBlank", 15L },
    { "vdOutSetup", 13L },
    { "vdOutVStandards", 4L },
    { "vdPAL", 2L },
    { "vdRAMPageSel", 201L },
    { "vdRGB50", 128L },
    { "vdRGB60", 64L },
    { "vdSECAM", 4L },
    { "vdSNTSC", 8L },
    { "vdSPAL", 16L },
    { "vdSSECAM", 32L },
    { "vdTextMonoOver", 20L },
    { "vdTrue", 1L },
    { "vdUnImplemented", 8703L },
    { "vdVBLIntRequest", 207L },
    { "vdVBLInterrupt", 202L },
    { "vdVBlank", 1L },
    { "vdVerticalBlank", 130L },
    { "vdVideoDetect", 51L },
    { "vdVideoOverlay", 1L },
    { "vdYes", 1L },
    { "venice", 5L },
    { "versionErr", 74L },
    { "volDirFull", 73L },
    { "volNotFound", 69L },
    { "volumeFull", 72L },
    { "volumeFullErr", 72L },
    { "volumeNotFound", 69L },
    { "wBehind", 9L },
    { "wCalcRgns", 2L },
    { "wCallDefProc", 10L },
    { "wCalledSysEdit", 30L },
    { "wClickCalled", 18L },
    { "wClosedNDA", 29L },
    { "wDispose", 4L },
    { "wDraw", 0L },
    { "wGetColorTable", 22L },
    { "wGetDataSize", 19L },
    { "wGetDrag", 5L },
    { "wGetDrawInfo", 25L },
    { "wGetEndInfoDraw", 27L },
    { "wGetFrameFlag", 23L },
    { "wGetInfoDraw", 17L },
    { "wGetInfoRect", 24L },
    { "wGetInfoRefCon", 16L },
    { "wGetMaxGrow", 13L },
    { "wGetOrgMask", 12L },
    { "wGetOrigin", 18L },
    { "wGetPage", 15L },
    { "wGetScroll", 14L },
    { "wGetStartInfoDraw", 26L },
    { "wGetTitle", 21L },
    { "wGetZoomRect", 20L },
    { "wGrowFrame", 6L },
    { "wHAxisOnly", 1L },
    { "wHit", 1L },
    { "wHitFrame", 32L },
    { "wInContent", 19L },
    { "wInControl", 33L },
    { "wInControlMenu", 34L },
    { "wInDesk", 16L },
    { "wInDeskItem", 26L },
    { "wInDrag", 20L },
    { "wInFrame", 27L },
    { "wInGoAway", 22L },
    { "wInGrow", 21L },
    { "wInInfo", 24L },
    { "wInMenuBar", 17L },
    { "wInSpecial", 25L },
    { "wInSysWindow", 32768L },
    { "wInZoom", 23L },
    { "wInactMenu", 28L },
    { "wNew", 3L },
    { "wNewSize", 32L },
    { "wNoConstraint", 0L },
    { "wNoHit", 0L },
    { "wPos", 8L },
    { "wRecSize", 7L },
    { "wSetColorTable", 10L },
    { "wSetDataSize", 7L },
    { "wSetFrameFlag", 11L },
    { "wSetInfoDraw", 5L },
    { "wSetInfoRefCon", 4L },
    { "wSetMaxGrow", 1L },
    { "wSetOrgMask", 0L },
    { "wSetOrigin", 6L },
    { "wSetPage", 3L },
    { "wSetScroll", 2L },
    { "wSetTitle", 9L },
    { "wSetZoomRect", 8L },
    { "wStartDrawing", 29L },
    { "wStartGrow", 31L },
    { "wStartMove", 30L },
    { "wTask", 33L },
    { "wTrackZoom", 31L },
    { "wVAxisOnly", 2L },
    { "wZoomWindow", 28L },
    { "white", 4095L },
    { "widMaxSize", 1L },
    { "windSize", 212L },
    { "wmNotStartedUp", 4097L },
    { "wmTaskRecSize", 46L },
    { "writeEnable", 2L },
    { "writeMicroMem", 8L },
    { "writeProtectErr", 43L },
    { "writeProtected", 3088L },
    { "xCloseEvt", 1001L },
    { "xCursorWithin", 1300L },
    { "xDialogStyle", 3L },
    { "xHidePalettesEvt", 1004L },
    { "xOpenEvt", 1000L },
    { "xRectStyle", 1L },
    { "xShadowStyle", 2L },
    { "xShowPalettesEvt", 1005L },
    { "xWindoidStyle", 0L },
    { "xorMItemHilite", 32L },
    { "xorTitleHilite", 32L },
    { "yellow", 4080L },
    { "zapfChancery", 18L },
    { "zapfDingbats", 13L },
    { "zeroSize", 2L },
};
#define SIG_NCONSTS 2251

#endif /* SIGDB_GEN_H */
