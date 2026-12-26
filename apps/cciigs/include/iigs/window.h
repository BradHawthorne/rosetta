/* window.h - IIgs Window Manager (Tool $0E) for cciigs */
#ifndef _IIGS_WINDOW_H
#define _IIGS_WINDOW_H

#include <iigs/types.h>

/* Window descriptor flags */
#define fHasClose     0x0001
#define fHasZoom      0x0002
#define fMoved        0x0004
#define fHasGrow      0x0008
#define fBScroll      0x0800
#define fRScroll      0x1000
#define fAlert        0x2000
#define fVis          0x0020

/* Window frame types */
#define wNoFrame      0x0000
#define wDocFrame     0x0001
#define wDBoxFrame    0x0002
#define wRDocFrame    0x0003
#define wAlertFrame   0x0004

/* Part codes */
#define wInDesk       0x0010
#define wInMenuBar    0x0011
#define wInContent    0x0013
#define wInDrag       0x0014
#define wInGrow       0x0015
#define wInGoAway     0x0016
#define wInZoom       0x0017
#define wInInfo       0x0018

/* Window record (simplified) */
typedef struct GrafPort WindowRecord;
typedef WindowRecord *WindowPtr;

/* Window parameter block */
typedef struct {
    Word paramLength;
    Word wFrameBits;
    Pointer wTitle;
    LongWord wRefCon;
    Rect wZoom;
    Handle wColor;
    Word wYOrigin;
    Word wXOrigin;
    Word wDataH;
    Word wDataW;
    Word wMaxH;
    Word wMaxW;
    Word wScrollVer;
    Word wScrollHor;
    Word wPageVer;
    Word wPageHor;
    LongWord wInfoRefCon;
    Word wInfoHeight;
    LongWord wFrameDefProc;
    Pointer wInfoDefProc;
    Pointer wContDefProc;
    Rect wPosition;
    LongWord wPlane;
    Pointer wStorage;
} ParamList;

/* Window Manager calls */
void WindStartUp(Word userID);
void WindShutDown(void);
Word WindVersion(void);

/* Window operations */
WindowPtr NewWindow(ParamList *params);
void CloseWindow(WindowPtr window);
void DisposeWindow(WindowPtr window);
WindowPtr GetWMgrPort(void);
void SetSysWindow(WindowPtr window);

/* Window attributes */
Boolean FrontWindow(void);
void SelectWindow(WindowPtr window);
void ShowWindow(WindowPtr window);
void HideWindow(WindowPtr window);
void MoveWindow(Word newX, Word newY, WindowPtr window);
void SizeWindow(Word newW, Word newH, WindowPtr window);
void SetContentDraw(Pointer drawProc, WindowPtr window);
void BringToFront(WindowPtr window);
void SendBehind(WindowPtr window, WindowPtr behindWindow);
void SetWTitle(Pointer title, WindowPtr window);
Pointer GetWTitle(WindowPtr window);
void SetWRefCon(LongWord refCon, WindowPtr window);
LongWord GetWRefCon(WindowPtr window);

/* Update/drawing */
void BeginUpdate(WindowPtr window);
void EndUpdate(WindowPtr window);
void InvalRect(Rect *r);
void ValidRect(Rect *r);

/* Content */
void SetContentOrigin(Word xOrigin, Word yOrigin, WindowPtr window);
Point FindWindow(Word *partCode, Word xPos, Word yPos);
void DragWindow(Word startMode, Word startX, Word startY,
                LongWord boundsAddr, WindowPtr window);
void GrowWindow(Word minW, Word minH, Word maxW, Word maxH, WindowPtr window);
void TrackGoAway(Word startX, Word startY, WindowPtr window);
void TrackZoom(Word startX, Word startY, WindowPtr window);

#endif /* _IIGS_WINDOW_H */
