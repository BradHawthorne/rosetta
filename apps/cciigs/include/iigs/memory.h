/* memory.h - IIgs Memory Manager (Tool $02) for cciigs */
#ifndef _IIGS_MEMORY_H
#define _IIGS_MEMORY_H

#include <iigs/types.h>

/* Memory attribute flags */
#define attrLocked    0x8000
#define attrFixed     0x4000
#define attrNoPurge   0x0000
#define attrPurge1    0x0100
#define attrPurge2    0x0200
#define attrPurge3    0x0300
#define attrNoSpec    0x0008
#define attrPage      0x0004

/* Memory Manager calls */
Word MMStartUp(void);
void MMShutDown(Word userID);
Word MMVersion(void);
void MMReset(void);
Word MMStatus(void);

/* Handle operations */
Handle NewHandle(LongWord size, Word userID, Word attr, Pointer location);
void DisposeHandle(Handle h);
LongWord GetHandleSize(Handle h);
void SetHandleSize(LongWord size, Handle h);
Handle FindHandle(Pointer addr);
Pointer *DereferenceHandle(Handle h);
void HLock(Handle h);
void HUnlock(Handle h);
void SetPurge(Word purgeLevel, Handle h);
void CompactMem(void);
void PurgeAll(Word userID);

/* Pointer operations */
Pointer NewPointer(LongWord size, Word userID, Word attr);
void DisposePointer(Pointer p);
LongWord GetPointerSize(Pointer p);

/* Memory info */
LongWord TotalMem(void);
LongWord MaxBlock(void);
LongWord FreeMem(void);
void CheckHandle(Handle h);
void ReallocHandle(LongWord size, Word userID, Word attr, Pointer location, Handle h);

/* Block operations */
void HandToHand(Handle src, Handle dest, LongWord count);
void HandToPtr(Handle src, Pointer dest, LongWord count);
void PtrToHand(Pointer src, Handle dest, LongWord count);
void BlockMove(Pointer src, Pointer dest, LongWord count);

#endif /* _IIGS_MEMORY_H */
