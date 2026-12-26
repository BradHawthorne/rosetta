/**
 * @file libcg_types.h
 * @brief Base type system for the code generator
 *
 * Defines the intermediate types used by the p-code IR.
 * These map to 65816 storage sizes and calling conventions.
 */

#ifndef LIBCG_TYPES_H
#define LIBCG_TYPES_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Base type classification for p-code operands.
 * Modeled after ORCA's baseTypeEnum.
 */
typedef enum {
    CG_TYPE_BYTE,       /* signed 8-bit */
    CG_TYPE_UBYTE,      /* unsigned 8-bit */
    CG_TYPE_WORD,       /* signed 16-bit (native int on 65816) */
    CG_TYPE_UWORD,      /* unsigned 16-bit */
    CG_TYPE_LONG,       /* signed 32-bit */
    CG_TYPE_ULONG,      /* unsigned 32-bit */
    CG_TYPE_LLONG,      /* signed 64-bit */
    CG_TYPE_ULLONG,     /* unsigned 64-bit */
    CG_TYPE_REAL,       /* 32-bit float (SANE single) */
    CG_TYPE_DOUBLE,     /* 64-bit float (SANE double) */
    CG_TYPE_COMP,       /* 64-bit integer (SANE comp) */
    CG_TYPE_EXTENDED,   /* 80-bit float (SANE extended) */
    CG_TYPE_STRING,     /* string constant */
    CG_TYPE_VOID,       /* no value */
    CG_TYPE_POINTER,    /* 32-bit pointer (bank + offset) */
    CG_TYPE_COUNT
} cg_type_t;

/** Size in bytes of each base type */
static inline int cg_type_size(cg_type_t type) {
    switch (type) {
        case CG_TYPE_BYTE:
        case CG_TYPE_UBYTE:     return 1;
        case CG_TYPE_WORD:
        case CG_TYPE_UWORD:     return 2;
        case CG_TYPE_LONG:
        case CG_TYPE_ULONG:
        case CG_TYPE_REAL:
        case CG_TYPE_POINTER:   return 4;
        case CG_TYPE_LLONG:
        case CG_TYPE_ULLONG:
        case CG_TYPE_DOUBLE:
        case CG_TYPE_COMP:      return 8;
        case CG_TYPE_EXTENDED:  return 10;
        default:                return 0;
    }
}

/** Check if type is an integer type */
static inline bool cg_type_is_integer(cg_type_t type) {
    return type >= CG_TYPE_BYTE && type <= CG_TYPE_ULLONG;
}

/** Check if type is unsigned */
static inline bool cg_type_is_unsigned(cg_type_t type) {
    return type == CG_TYPE_UBYTE || type == CG_TYPE_UWORD ||
           type == CG_TYPE_ULONG || type == CG_TYPE_ULLONG;
}

/** Check if type is a floating point type */
static inline bool cg_type_is_float(cg_type_t type) {
    return type == CG_TYPE_REAL || type == CG_TYPE_DOUBLE ||
           type == CG_TYPE_COMP || type == CG_TYPE_EXTENDED;
}

/** Check if type requires 64-bit handling */
static inline bool cg_type_is_quad_sized(cg_type_t type) {
    return type == CG_TYPE_LLONG || type == CG_TYPE_ULLONG;
}

/**
 * Reserved bytes at bottom of DP frame for codegen scratch.
 * Layout:
 *   $00-$01   (currently unused — future: function return slot)
 *   $02-$05   PC_IND / PC_STO 32-bit pointer (24-bit address + padding)
 *   $04-$0B   arithmetic scratch (overlaps pointer when no indirect op runs)
 *   $0C-$0E   frame self-pointer (CG_DP_FP) — a 24-bit pointer used for
 *             large-frame locals where offset > 255.  Set in PC_ENT
 *             prologue: TDC / STA $0C / STZ $0E (DP + bank 0).  Access is
 *             via LDA [$0C],Y (DP-indirect-LONG-indexed) so it resolves in
 *             bank 0 — where the stack/frame always live — regardless of
 *             DBR.  A bare ($0C),Y resolved in the DBR bank and read the
 *             wrong bank when the program loaded outside bank 0.
 *   $0F       padding (keeps the reserved region even)
 * User locals must start above this (CG_DP_RESERVED = 16).
 */
#define CG_DP_RESERVED 16
/** DP offset of the frame self-pointer (set in prologue by PC_ENT;
 *  a 24-bit pointer used by large-frame local access via LDA [$0C],Y). */
#define CG_DP_FP       12

/** Check if type fits in 16 bits (can use A register directly) */
static inline bool cg_type_is_word_sized(cg_type_t type) {
    return type == CG_TYPE_BYTE || type == CG_TYPE_UBYTE ||
           type == CG_TYPE_WORD || type == CG_TYPE_UWORD;
}

/** Check if type requires 32-bit handling */
static inline bool cg_type_is_long_sized(cg_type_t type) {
    return type == CG_TYPE_LONG || type == CG_TYPE_ULONG || type == CG_TYPE_POINTER;
}

#ifdef __cplusplus
}
#endif

#endif /* LIBCG_TYPES_H */
