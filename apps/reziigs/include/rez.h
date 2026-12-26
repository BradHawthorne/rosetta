/*
 * rez.h - Apple IIgs Resource Compiler Public API
 * Part of the Rosetta toolchain
 */

#ifndef REZ_H
#define REZ_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/*===========================================================================
 * Version Information
 *===========================================================================*/

#define REZIIGS_VERSION_MAJOR 1
#define REZIIGS_VERSION_MINOR 0
#define REZIIGS_VERSION_PATCH 0
#define REZIIGS_VERSION_STRING "1.0.0"

/*===========================================================================
 * Resource Types (Apple IIgs Standard)
 *
 * Values match Apple's canonical TypesIIGS.r / Types.rez (the ORCA-compatible
 * template carrying the Apple Computer Inc. 1988-1992 copyright).  Earlier
 * Rosetta builds had an internally-invented table with incorrect values and
 * a few non-canonical names (rIconWindow, rControlColor, rFinderInfo); those
 * were replaced with the real Apple symbols when the reziigs corpus gate
 * was wired to Apple's TypesIIGS.r.
 *===========================================================================*/

/* Core resource types */
#define rIcon               0x8001
#define rPicture            0x8002
#define rControlList        0x8003
#define rControlTemplate    0x8004
#define rC1InputString      0x8005
#define rPString            0x8006
#define rStringList         0x8007
#define rMenuBar            0x8008
#define rMenu               0x8009
#define rMenuItem           0x800A
#define rTextForLETextBox2  0x800B
#define rCtlDefProc         0x800C
#define rCtlColorTbl        0x800D
#define rWindParam1         0x800E
#define rWindParam2         0x800F
#define rWindColor          0x8010
#define rTextBlock          0x8011
#define rStyleBlock         0x8012
#define rToolStartup        0x8013
#define rResName            0x8014
#define rAlertString        0x8015
#define rText               0x8016
#define rCodeResource       0x8017
#define rCDEVCode           0x8018
#define rCDEVFlags          0x8019
#define rTwoRects           0x801A
#define rFileType           0x801B
#define rListRef            0x801C
#define rCString            0x801D
#define rXCMD               0x801E
#define rXFCN               0x801F
#define rErrorString        0x8020
#define rKTransTable        0x8021
#define rWString            0x8022
#define rC1OutputString     0x8023
#define rSoundSample        0x8024
#define rTERuler            0x8025
#define rFSequence          0x8026
#define rCursor             0x8027
#define rItemStruct         0x8028
#define rVersion            0x8029
#define rComment            0x802A
#define rBundle             0x802B
#define rFinderPath         0x802C
#define rPaletteWindow      0x802D
#define rTaggedStrings      0x802E
#define rPatternList        0x802F
#define rRectList           0xC001
#define rPrintRecord        0xC002
#define rFont               0xC003

/* Custom scheme resource: an application-defined theme/scheme bundle carried
 * as a raw (untemplated) resource payload. */
#define rCustomScheme       0xC0DE

/* Legacy aliases for tools that referred to resources that don't have
   canonical Apple Rez names; map to the closest Apple equivalent so
   existing code continues to compile but new code should use the
   canonical names above. */
#define rWindow             rWindParam1
#define rControl            rControlTemplate
#define rAlert              rAlertString
#define rSound              rSoundSample

/*===========================================================================
 * Resource Attributes
 *===========================================================================*/

/* Apple's values: GSToolbox/ResourceMgr/Resource.a (res* bits) and the Memory
   Manager attributes the attribute word carries (resMemAttr $C31C).  Confirmed
   on the shipped GS/OS 6.0.1 SETSTART and FINDER forks (test_rez_attr_bits.py). */
#define resChanged      0x0020  /* Resource has been changed */
#define resPreLoad      0x0040  /* Load when opening resource file */
#define resProtected    0x0080  /* Protected from writing */
#define resAbsLoad      0x0400  /* Load at absolute address */
#define resConverter    0x0800  /* Resource is a converter */
#define resMemAttr      0xC31C  /* Memory attribute mask (passed to NewHandle) */
#define attrLocked      0x8000  /* Resource is locked in memory */
#define attrFixed       0x4000  /* Resource at fixed address */
#define attrNoCross     0x0010  /* Don't cross bank boundary */
#define resNoCross      attrNoCross
#define attrNoBankCross attrNoCross
#define attrNoSpec      0x0008  /* No special memory */
#define attrPage        0x0004  /* Page aligned */
#define attrPurgeable   0x0000  /* Not purgeable (purge level 0) */

/* Purge levels (attribute bits 8-9) */
#define purgeable1      0x0100
#define purgeable2      0x0200
#define purgeable3      0x0300

/*===========================================================================
 * Data Structures
 *===========================================================================*/

/* Resource entry */
typedef struct {
    uint16_t type;          /* Resource type */
    uint32_t id;            /* Resource ID */
    char    *name;          /* Optional resource name */
    uint16_t attr;          /* Resource attributes */
    uint8_t *data;          /* Resource data */
    size_t   data_size;     /* Data size in bytes */
} rez_resource_t;

/* Resource file context */
typedef struct {
    rez_resource_t *resources;  /* Array of resources */
    size_t          count;      /* Number of resources */
    size_t          capacity;   /* Allocated capacity */
    char           *error;      /* Last error message */
    size_t          warning_count; /* Number of validation warnings */
    /* Ledger REZ-01.  Set from `rez_options_t.strict` at compile time so
     * `rez_add_resource` -- which has no options pointer -- can tell a
     * duplicate that should warn from one that should fail. */
    bool            strict;     /* --strict: duplicates are errors */
    /* Ledger REZ-20.  Finder information for rFileMemo (set by -t/-c). */
    bool            has_finder_info;
    uint8_t         finder_type[4];     /* 'p' + ProDOS type + aux, or a Mac type */
    uint8_t         finder_creator[4];
    char            memo_name[32];      /* final product name, <= 31 chars */
} rez_file_t;

/* Compiler options */
typedef struct {
    const char **include_paths; /* Include search paths */
    int          include_count; /* Number of include paths */
    bool         verbose;       /* Verbose output */
    bool         debug;         /* Debug mode */
    const char  *output_format; /* "resource", "applesingle", "binary" */
    /* Ledger REZ-19.  Command-line defines, each "NAME" or "NAME=VALUE",
     * compiled as if `#define NAME [VALUE]` began the source (Apple Rez
     * `-d[efine] macro[=data]`). */
    const char **defines;
    int          define_count;
    bool         strict;        /* --strict: fail loud on an UNKNOWN resource
                                 * attribute name instead of silently dropping
                                 * it (a silent drop = wrong resource flags, a
                                 * fidelity trap on real Apple installer .r).
                                 * Default OFF: the known-attr table absorbs the
                                 * documented names; unknown ones warn (OFF) or
                                 * error (ON). */
} rez_options_t;

/*===========================================================================
 * Public API
 *===========================================================================*/

/* Create/destroy resource file context */
rez_file_t* rez_file_create(void);
void rez_file_free(rez_file_t *rf);

/* Compile Rez source file */
bool rez_compile(rez_file_t *rf, const char *source_path,
                 const rez_options_t *options);

/* Add resource programmatically */
bool rez_add_resource(rez_file_t *rf, uint16_t type, uint32_t id,
                      const char *name, uint16_t attr,
                      const uint8_t *data, size_t data_size);

/* Find resource by type and ID */
rez_resource_t* rez_find_resource(rez_file_t *rf, uint16_t type, uint32_t id);

/* Output functions */
bool rez_write_resource_fork(rez_file_t *rf, const char *output_path);
bool rez_write_applesingle(rez_file_t *rf, const char *output_path);
bool rez_write_binary(rez_file_t *rf, const char *output_path);

/* Ledger REZ-20: Apple Rez -t[ype] / -c[reator] and the output name.  When set,
 * rez_write_resource_fork fills rFileMemo (file +12..+139) the way Apple's
 * shipped forks carry it; when not set the memo stays zero. */
bool rez_parse_file_type(const char *text, uint8_t out[4]);     /* -t */
bool rez_parse_file_creator(const char *text, uint8_t out[4]);  /* -c */
void rez_set_finder_info(rez_file_t *rf, const uint8_t type[4],
                         const uint8_t creator[4], const char *output_path);

/* Get error message */
const char* rez_get_error(rez_file_t *rf);

/* Utility functions */
const char* rez_type_name(uint16_t type);
uint16_t rez_type_from_name(const char *name);

#endif /* REZ_H */
