/* event.h - IIgs Event Manager (Tool $06) for cciigs */
#ifndef _IIGS_EVENT_H
#define _IIGS_EVENT_H

#include <iigs/types.h>

/* Event codes */
#define nullEvt         0x0000
#define mouseDownEvt    0x0001
#define mouseUpEvt      0x0002
#define keyDownEvt      0x0003
#define autoKeyEvt      0x0005
#define updateEvt       0x0006
#define activateEvt     0x0008
#define switchEvt       0x0009
#define deskAccEvt      0x000A
#define app1Evt         0x000C
#define app2Evt         0x000D
#define app3Evt         0x000E
#define app4Evt         0x000F

/* Event modifiers */
#define activeFlag      0x0001
#define btnState        0x0080
#define btn1State       0x0040
#define shiftKey        0x0200
#define ctrlKey         0x0400
#define optionKey       0x0800
#define appleKey        0x0100
#define keyPad          0x2000

/* Event masks */
#define mDownMask       0x0002
#define mUpMask         0x0004
#define keyDownMask     0x0008
#define autoKeyMask     0x0020
#define updateMask      0x0040
#define activeMask      0x0100
#define everyEvent      0xFFFF

/* Event record */
typedef struct {
    Word what;              /* Event type */
    LongWord message;       /* Event-specific data */
    LongWord when;          /* Tick count */
    Point where;            /* Mouse location */
    Word modifiers;         /* Modifier flags */
} EventRecord;

/* Event Manager calls */
Word EMStartUp(Word dPageAddr, Word queueSize, Word xMinClamp,
               Word yMinClamp, Word xMaxClamp, Word yMaxClamp, Word userID);
void EMShutDown(void);
Word EMVersion(void);

/* Event handling */
Boolean GetNextEvent(Word eventMask, EventRecord *event);
Boolean EventAvail(Word eventMask, EventRecord *event);
void FlushEvents(Word eventMask, Word stopMask);
Boolean WaitNextEvent(Word eventMask, EventRecord *event,
                      LongWord sleep, Handle mouseRgn);
Boolean StillDown(void);
Boolean WaitMouseUp(void);
void GetMouse(Point *mouseLoc);

/* Button */
Boolean Button(Word btnNum);

/* Key */
void SetEventMask(Word mask);
Word GetOSEvent(Word mask, EventRecord *event);
void PostEvent(Word eventCode, LongWord eventMsg);
void SetAutoKeyLimit(Word newLimit);

/* Cursor */
void ObscureCursor(void);

/* Keyboard */
Word GetKeyTranslation(void);
void SetKeyTranslation(Word mode);
void FakeMouse(Word statusMode, Word xPos, Word yPos, Word button);

#endif /* _IIGS_EVENT_H */
