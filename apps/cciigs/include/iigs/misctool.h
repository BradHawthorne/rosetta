/* misctool.h - IIgs Misc Tool Set (Tool $03) for cciigs */
#ifndef _IIGS_MISCTOOL_H
#define _IIGS_MISCTOOL_H

#include <iigs/types.h>

/* Misc Tool calls */
Word MTStartUp(void);
void MTShutDown(void);
Word MTVersion(void);
void MTReset(void);
Word MTStatus(void);

/* System info */
LongWord GetTick(void);
Word GetIRQEnable(void);
void SetIRQEnable(Word enable);
void SysBeep(void);
void SysBeep2(Word duration);
Word GetNewID(Word kind);
void DeleteID(Word userID);

/* String utilities */
Word Int2Hex(LongWord value, Pointer buffer, Word digits);
Word Hex2Int(Pointer text, Word length);
Long2Hex(LongWord value, Pointer buffer, Word digits);
Word Int2Dec(LongWord value, Pointer buffer, Word length, Word flags);
LongWord Dec2Int(Pointer text, Word length, Word flags);

/* Time */
typedef struct {
    Byte second;
    Byte minute;
    Byte hour;
    Byte year;
    Byte day;
    Byte month;
    Byte extra;
    Byte weekDay;
} TimeRec;

void ReadTimeHex(TimeRec *time);
void WriteTimeHex(TimeRec *time);
void ReadAsciiTime(Pointer buffer);

/* Environment */
void SetVector(Word vecNum, Pointer addr);
Pointer GetVector(Word vecNum);
Word GetAddr(Word refNum);

#endif /* _IIGS_MISCTOOL_H */
