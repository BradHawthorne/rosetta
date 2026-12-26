/* resources.h - IIgs Resource Manager (Tool $1E) for cciigs.
 *
 * C-callable declarations for the genuine GS/OS Resource Manager. Each call is
 * a thin asm glue stub (stdlib/toolbox/resource_glue.s) that bridges the cciigs
 * C ABI to the toolbox dispatch (LDX #callword / JSL $E10000). This is the
 * first C-linkable toolbox glue in the toolchain -- it lets a C program open
 * and load the resource forks the reziigs/diskiigs pipeline now deploys.
 *
 * Callwords are (func << 8) | $1E; they match stdlib/toolbox/resource.macros.asm.
 */
#ifndef _IIGS_RESOURCES_H
#define _IIGS_RESOURCES_H

#include <iigs/types.h>

/* openAccess flags for OpenResourceFile */
#define readEnable    0x0001
#define writeEnable   0x0002

/* Common resource types */
#define rIcon         0x8001
#define rPString      0x8006
#define rCString      0x801D
#define rResName      0x8014

/* Lifecycle */
void     ResourceStartUp(Word userID);
void     ResourceShutDown(void);
Word     ResourceVersion(void);

/* Files */
Word     OpenResourceFile(Word openAccess, Pointer resourceMapPtr, Pointer fileName);
void     CloseResourceFile(Word fileID);

/* Resources */
Handle   LoadResource(Word resType, LongWord resID);
LongWord GetResourceSize(Word resType, LongWord resID);
Handle   RMLoadNamedResource(Word resType, StringPtr name);

#endif /* _IIGS_RESOURCES_H */
