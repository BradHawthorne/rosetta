/*
 * Types.r - Standard Apple IIgs Resource Type Definitions
 * Part of the Rosetta toolchain
 */

/* Resource type codes (APW syntax compatible): public Resource Manager facts
 * (Apple IIgs Toolbox Reference vol. 3, ch. 45), matching include/rez.h.
 * Independent Rosetta definition; not affiliated with or endorsed by Apple.
 * ROS-4: this list had rMenuBar $8002, rMenu $8003, rMenuItem $8004 and a
 * dozen more wrong, so a menu bar compiled through it was never found
 * (NewMenuBar2: resource $8008 not found, error $1E06). */
#define rIcon               $8001
#define rPicture            $8002
#define rControlList        $8003
#define rControlTemplate    $8004
#define rC1InputString      $8005
#define rPString            $8006
#define rStringList         $8007
#define rMenuBar            $8008
#define rMenu               $8009
#define rMenuItem           $800A
#define rTextForLETextBox2  $800B
#define rCtlDefProc         $800C
#define rCtlColorTbl        $800D
#define rWindParam1         $800E
#define rWindParam2         $800F
#define rWindColor          $8010
#define rTextBlock          $8011
#define rStyleBlock         $8012
#define rToolStartup        $8013
#define rResName            $8014
#define rAlertString        $8015
#define rText               $8016
#define rCodeResource       $8017
#define rCDEVCode           $8018
#define rCDEVFlags          $8019
#define rTwoRects           $801A
#define rFileType           $801B
#define rListRef            $801C
#define rCString            $801D
#define rXCMD               $801E
#define rXFCN               $801F
#define rErrorString        $8020
#define rKTransTable        $8021
#define rWString            $8022
#define rC1OutputString     $8023
#define rSoundSample        $8024
#define rTERuler            $8025
#define rFSequence          $8026
#define rCursor             $8027
#define rItemStruct         $8028
#define rVersion            $8029
#define rComment            $802A
#define rBundle             $802B
#define rFinderPath         $802C
#define rPaletteWindow      $802D
#define rTaggedStrings      $802E
#define rPatternList        $802F
#define rRectList           $C001
#define rPrintRecord        $C002
#define rFont               $C003
#define rCustomScheme       $C0DE

/* Older names this file used, kept as aliases of the real types */
#define rWindow             $800E   /* rWindParam1 */
#define rControl            $8004   /* rControlTemplate */
#define rControlColor       $800D   /* rCtlColorTbl */
#define rSound              $8024   /* rSoundSample */

/* Reference kinds and where the Menu Manager reads them (APW TypesIIGS.r
 * names; values from the ORCA headers' equates -- refIsResource 2,
 * mRefResource $8000, itemDivider $40 ... -- and, for itemRefShift, measured
 * in GSSquared ROM 3 with GS/OS 6.0.1's own Menu Manager: ROS-4's menus
 * guessed $0200 for "items are resources" and NewMenuBar2 built menus with
 * NO items, so no key equivalent ever matched; $2000 gives every item). */
#define refIsPointer        $0000
#define refIsHandle         $0001
#define refIsResource       $0002
#define menuTitleRefShift   $4000   /* rMenu flags bits 14-15: the title */
#define itemRefShift        $1000   /* rMenu flags bits 12-13: the items */
#define itemTitleRefShift   $4000   /* rMenuItem flags bits 14-15: the name */
#define itemStructRefShift  $0100   /* rMenuItem flags bits 8-9: the struct */

/* rMenu flags */
#define fAllowCache         $0008
#define fCustom             $0010
#define fXOR                $0020
#define fDisabled           $0080

/* rMenuItem flags */
#define fBold               $0001
#define fItalic             $0002
#define fUnderline          $0004
#define fDivider            $0040
#define fItemStruct         $0400
#define fOutline            $0800
#define fShadow             $1000

/* Resource attributes */
#define resChanged      $0020
#define resPreLoad      $0040
#define resProtected    $0080
#define resAbsLoad      $0400
#define resNoCross      $0010
#define resConverter    $0800
#define attrLocked      $8000
#define attrFixed       $4000
#define attrNoBankCross $0010
#define attrPage        $0004
#define attrNoSpec      $0008

/* Purgeable levels (Apple: GSToolbox/ResourceMgr/Resource.a, attribute bits 8-9) */
#define purgeable1      $0100
#define purgeable2      $0200
#define purgeable3      $0300

/* Version resource constants */
#define development     $20
#define alpha           $40
#define beta            $60
#define final           $80
#define release         $A0

/* Country codes */
#define verUS           0
#define verFrance       1
#define verBritain      2
#define verGermany      3
#define verItaly        4
#define verNetherlands  5
#define verBelgiumLux   6
#define verSweden       7
#define verSpain        8
#define verDenmark      9
#define verPortugal     10
#define verFrCanada     11
#define verNorway       12
#define verIsrael       13
#define verJapan        14
#define verAustralia    15
#define verArabic       16
#define verFinland      17
#define verFrSwiss      18
#define verGrSwiss      19
#define verGreece       20
#define verIceland      21
