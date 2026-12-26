/* control.h - IIgs Control Manager (Tool $10) for cciigs */
#ifndef _IIGS_CONTROL_H
#define _IIGS_CONTROL_H

#include <iigs/types.h>

/* Control part codes */
#define noPart      0
#define thumbPart   129
#define upArrow     5
#define downArrow   6
#define pageUp      7
#define pageDown    8

/* Control record */
typedef struct ControlRecord {
    struct ControlRecord **ctlNext;
    WindowPtr ctlOwner;
    Rect ctlRect;
    Word ctlFlag;
    Word ctlHilite;
    Word ctlValue;
    LongWord ctlProc;
    LongWord ctlAction;
    LongWord ctlData;
    LongWord ctlRefCon;
    Handle ctlColor;
    /* more fields ... */
} ControlRecord, *CtlPtr, **CtlHandle;

/* Control Manager calls */
void CtlStartUp(Word userID, Word dPageAddr);
void CtlShutDown(void);
Word CtlVersion(void);

/* Control operations */
CtlHandle NewControl(WindowPtr window, Rect *boundsRect,
                     Pointer title, Word visible, Word value,
                     LongWord param1, LongWord param2,
                     LongWord defProc);
void DisposeControl(CtlHandle control);
void KillControls(WindowPtr window);
void ShowControl(CtlHandle control);
void HideControl(CtlHandle control);
void DrawControls(WindowPtr window);
void DrawOneCtl(CtlHandle control);

/* Value */
Word GetCtlValue(CtlHandle control);
void SetCtlValue(Word value, CtlHandle control);
Word GetCtlMin(CtlHandle control);
void SetCtlMin(Word min, CtlHandle control);
Word GetCtlMax(CtlHandle control);
void SetCtlMax(Word max, CtlHandle control);

/* Tracking */
Word TrackControl(Word startX, Word startY, Pointer actionProc, CtlHandle control);
Word FindControl(Word *partCode, Word xPos, Word yPos, WindowPtr window);
void MoveControl(Word newX, Word newY, CtlHandle control);
void SizeControl(Word newW, Word newH, CtlHandle control);

/* Misc */
void SetCtlRefCon(LongWord refCon, CtlHandle control);
LongWord GetCtlRefCon(CtlHandle control);
void HiliteControl(Word hiliteState, CtlHandle control);

#endif /* _IIGS_CONTROL_H */
