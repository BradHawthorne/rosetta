/* menu.h - IIgs Menu Manager (Tool $0F) for cciigs */
#ifndef _IIGS_MENU_H
#define _IIGS_MENU_H

#include <iigs/types.h>

/* Menu bar flags */
#define mDrawBar    0x0000
#define mNoDrawBar  0x8000

/* Menu item flags */
#define itemDisabled  0x0080

/* Menu item ID macros */
#define appleMenu   0x0001

/* Menu record */
typedef struct {
    Word menuID;
    Word menuWidth;
    Word menuHeight;
    Handle menuProc;
    Word menuFlag;
    /* title and items follow */
} MenuRecord, *MenuPtr, **MenuHandle;

/* Menu Manager calls */
void MenuStartUp(Word userID, Word dPageAddr);
void MenuShutDown(void);
Word MenuVersion(void);

/* Menu bar */
void SetMenuBar(Handle menuBar);
Handle GetMenuBar(void);
void FixMenuBar(void);
void DrawMenuBar(void);

/* Menu operations */
void InsertMenu(MenuHandle menu, Word afterID);
void DeleteMenu(Word menuID);
MenuHandle GetMenuHandle(Word menuID);

/* Item operations */
void SetMenuFlag(Word flag, Word menuID);
void SetMItem(Pointer text, Word itemID);
void GetMItem(Pointer buffer, Word itemID);
void SetMItemMark(Word mark, Word itemID);
Word GetMItemMark(Word itemID);
void EnableMItem(Word itemID);
void DisableMItem(Word itemID);
void CheckMItem(Boolean checked, Word itemID);

/* Menu selection */
Word MenuSelect(EventRecord *event, Word taskMask);
Word MenuKey(EventRecord *event, Word taskMask);
void HiliteMenu(Boolean hilite, Word menuID);

/* Menu templates */
Handle NewMenu(Pointer menuTemplate);

#endif /* _IIGS_MENU_H */
