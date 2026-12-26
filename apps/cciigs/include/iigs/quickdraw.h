/* quickdraw.h - IIgs QuickDraw II (Tool $04) for cciigs */
#ifndef _IIGS_QUICKDRAW_H
#define _IIGS_QUICKDRAW_H

#include <iigs/types.h>

/* Screen modes */
#define mode320     0x0000
#define mode640     0x0080

/* Pen modes */
#define modeCopy    0
#define modeOR      1
#define modeXOR     2
#define modeBIC     3

/* Pattern */
typedef struct {
    Byte pat[32];
} Pattern;

/* LocInfo - describes a pixel image */
typedef struct {
    Word portSCB;           /* SCB for this port */
    Pointer ptrToPixImage;  /* Pointer to pixel data */
    Word width;             /* Width in bytes */
    Rect boundsRect;        /* Bounds rectangle */
} LocInfo;

/* GrafPort */
typedef struct {
    LocInfo portInfo;
    Rect portRect;
    Rect clipRgn;           /* Simplified: just rect, not region */
    Pattern pnPat;
    Word pnMode;
    Point pnSize;
    Point pnLoc;
    Word pnVis;
    Word pnMask;
    Word chFont;
    Word chStyle;
    Word chSize;
    Word txFace;
    ColorValue fgColor;
    ColorValue bgColor;
    Pointer userField;
    Word sysField;
} GrafPort, *GrafPortPtr;

/* QuickDraw calls */
void QDStartUp(Word dPageAddr, Word masterSCB, Word maxWidth, Word userID);
void QDShutDown(void);
Word QDVersion(void);

/* Port management */
GrafPortPtr OpenPort(GrafPortPtr port);
void ClosePort(GrafPortPtr port);
void SetPort(GrafPortPtr port);
GrafPortPtr GetPort(void);

/* Drawing */
void SetPenSize(Word width, Word height);
void SetPenMode(Word mode);
void SetPenPat(Pattern *pat);
void MoveTo(Word h, Word v);
void Move(Word dh, Word dv);
void LineTo(Word h, Word v);
void Line(Word dh, Word dv);

/* Rectangle operations */
void PaintRect(Rect *r);
void EraseRect(Rect *r);
void FrameRect(Rect *r);
void InvertRect(Rect *r);
void FillRect(Rect *r, Pattern *pat);

/* Oval operations */
void PaintOval(Rect *r);
void EraseOval(Rect *r);
void FrameOval(Rect *r);

/* Color */
void SetForeColor(ColorValue color);
void SetBackColor(ColorValue color);
ColorValue GetForeColor(void);
ColorValue GetBackColor(void);
void SetColorTable(Word tableNum, ColorTable *table);
void GetColorTable(Word tableNum, ColorTable *table);

/* Text */
void DrawChar(Word ch);
void DrawString(Pointer str);
void DrawCString(Pointer cstr);
void SetFont(Handle fontHandle);
Handle GetFont(void);
void SetTextFace(Word face);
Word GetTextFace(void);
void SetTextMode(Word mode);
Word StringWidth(Pointer str);
Word CharWidth(Word ch);

/* Pixel operations */
Word GetPixel(Word h, Word v);
void SetSolidPenPat(Word colorNum);

/* Scrolling */
void ScrollRect(Rect *r, Word dh, Word dv);

/* Clipping */
void ClipRect(Rect *r);
void SetClip(Handle rgn);
Handle GetClip(void);

#endif /* _IIGS_QUICKDRAW_H */
