/* locator.h - IIgs Tool Locator (Tool $01) for cciigs */
#ifndef _IIGS_LOCATOR_H
#define _IIGS_LOCATOR_H

#include <iigs/types.h>

/* Tool Locator calls */
Word TLStartUp(void);
void TLShutDown(void);
Word TLVersion(void);

/* Tool management */
void LoadTools(Pointer toolTable);
void UnloadTools(Pointer toolTable);
Word LoadOneTool(Word toolNum, Word minVersion);
void UnloadOneTool(Word toolNum);

/* Tool set info */
LongWord GetFuncPtr(Word toolNum, Word funcNum);
Word GetTSPtr(Word toolNum, Word funcNum);
Word GetWAP(Word toolNum, Pointer *wapPtr);
void SetWAP(Word toolNum, Pointer wapPtr);
Word TLMountVolume(Word boutX, Word boutY, Pointer line1, Pointer line2,
                   Pointer btn1, Pointer btn2);
Word TLTextMountVolume(Pointer line1, Pointer line2,
                       Pointer btn1, Pointer btn2);

/* Error handling */
Word GetToolError(void);
void SetToolError(Word error);

/* User ID */
Word GetUserID(void);
Word GetUserID2(Word reqType);
void SetUserID(Word userID);
void LoginUser(void);
void LogoutUser(void);

/* Heartbeat */
void SetHeartBeat(Pointer taskPtr);
void DelHeartBeat(Pointer taskPtr);

/* Firmware */
Word FWEntry(Word minorCall, Word majorCall);

#endif /* _IIGS_LOCATOR_H */
