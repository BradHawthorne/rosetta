/* dialog.h - IIgs Dialog Manager (Tool $15) for cciigs */
#ifndef _IIGS_DIALOG_H
#define _IIGS_DIALOG_H

#include <iigs/types.h>

/* Item types */
#define buttonItem    0x000A
#define checkItem     0x000B
#define radioItem     0x000C
#define scrollItem    0x000D
#define editItem      0x0011
#define iconItem      0x0012
#define picItem       0x0013
#define statText      0x000F
#define editLine      0x0011
#define userCtlItem   0x000E

/* Dialog record */
typedef struct {
    WindowRecord window;        /* Embedded window */
    Handle items;               /* Item list */
    /* more fields ... */
} DialogRecord, *DialogPtr;

/* Dialog template item */
typedef struct {
    Word itemID;
    Rect itemRect;
    Word itemType;
    Pointer itemDescr;
    Word itemValue;
    Word itemFlag;
    Pointer itemColor;
} DialogItem;

/* Dialog Manager calls */
void DialogStartUp(Word userID);
void DialogShutDown(void);
Word DialogVersion(void);

/* Dialog operations */
DialogPtr NewModalDialog(Rect *bounds, Word visible, LongWord refCon);
DialogPtr NewModelessDialog(Rect *bounds, Pointer title, Word behind,
                            Word visible, LongWord refCon);
void CloseDialog(DialogPtr dialog);
void DisposeDialog(DialogPtr dialog);
Word ModalDialog(Pointer filterProc);
Boolean IsDialogEvent(EventRecord *event);
void DialogSelect(EventRecord *event, DialogPtr *dialog, Word *itemHit);
void DrawDialog(DialogPtr dialog);

/* Item operations */
void NewDItem(DialogPtr dialog, Word itemID, Rect *bounds, Word itemType,
              Pointer itemDescr, Word value, Word flag, Pointer color);
void RemoveDItem(DialogPtr dialog, Word itemID);
Word GetDItemValue(DialogPtr dialog, Word itemID);
void SetDItemValue(Word value, DialogPtr dialog, Word itemID);
void GetDItemType(DialogPtr dialog, Word itemID, Word *itemType);
void HideDItem(DialogPtr dialog, Word itemID);
void ShowDItem(DialogPtr dialog, Word itemID);
void GetIText(DialogPtr dialog, Word itemID, Pointer buffer);
void SetIText(DialogPtr dialog, Word itemID, Pointer text);
void SelectIText(DialogPtr dialog, Word itemID, Word startSel, Word endSel);

/* Alert */
Word Alert(Pointer alertTemplate, Pointer filterProc);
Word NoteAlert(Pointer alertTemplate, Pointer filterProc);
Word CautionAlert(Pointer alertTemplate, Pointer filterProc);
Word StopAlert(Pointer alertTemplate, Pointer filterProc);

/* Param text */
void ParamText(Pointer p0, Pointer p1, Pointer p2, Pointer p3);

#endif /* _IIGS_DIALOG_H */
