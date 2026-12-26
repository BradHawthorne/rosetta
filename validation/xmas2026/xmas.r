/*
 * xmas.r - resource fork of the Rosetta Christmas 2026 demo (SYSTEM/START
 * and /XMAS2026).  Compiled by reziigs; the record layouts are the IIgs
 * Toolbox Reference's (Menu Manager rMenuBar/rMenu/rMenuItem templates,
 * Window Manager rAlertString, Resource Manager rVersion/rComment).
 */
#include "Types.r"

/* ---- type declarations (APW TypesIIGS.r layouts) ------------------------ */
type rPString { pstring; };
type rMenuBar { integer = 0; hex integer = $8000; array { hex longint; }; hex longint = 0; };
type rMenu {
    integer = 0;                    /* version */
    integer;                        /* menu ID */
    hex integer = refIsResource * menuTitleRefShift + refIsResource * itemRefShift + fAllowCache;
    hex longint;                    /* title: rPString */
    array { hex longint; };         /* item resource IDs */
    hex longint = 0;
};
type rMenuItem {
    integer = 0;                    /* version */
    integer;                        /* item ID */
    char; char;                     /* key equivalents */
    hex integer = 0;                /* check character */
    hex integer;                    /* name kind << itemTitleRefShift, fDivider ... */
    hex longint;                    /* title: rPString */
};
type rAlertString { cstring; };
type rVersion {
    reversebytes { hex byte; hex bitstring[4]; hex bitstring[4]; hex byte; hex byte; };
    integer;                        /* region: 0 = US */
    pstring; pstring;
};
type rComment { string; };
type rIcon { hex string; };

#define T  refIsResource * itemTitleRefShift
#define TD refIsResource * itemTitleRefShift + fDivider

/* ---- menu bar: Apple, File, Mode, Audio --------------------------------- */
resource rMenuBar (1) { { 1, 2, 3, 4 } };

resource rMenu (1) { 1, 1, { 257 } };
resource rMenu (2) { 2, 2, { 260, 299, 256 } };
resource rMenu (3) { 3, 3, { 302, 303, 304, 399, 305 } };
resource rMenu (4) { 4, 4, { 401 } };

resource rPString (1) { "@" };
resource rPString (2) { "  File  " };
resource rPString (3) { "  Mode  " };
resource rPString (4) { "  Audio  " };

resource rMenuItem (257) { 257, "", "", T, 257 };
resource rMenuItem (260) { 260, "S", "s", T, 260 };
resource rMenuItem (299) { 299, "", "", TD, 299 };
resource rMenuItem (256) { 256, "Q", "q", T, 256 };
resource rMenuItem (302) { 302, "2", "2", T, 302 };
resource rMenuItem (303) { 303, "3", "3", T, 303 };
resource rMenuItem (304) { 304, "4", "4", T, 304 };
resource rMenuItem (399) { 399, "", "", TD, 299 };
resource rMenuItem (305) { 305, "A", "a", T, 305 };
resource rMenuItem (401) { 401, "M", "m", T, 401 };

resource rPString (257) { "About Rosetta Christmas 2026..." };
resource rPString (260) { "Self-Test" };
resource rPString (299) { "-" };
resource rPString (256) { "Quit" };
resource rPString (302) { "Act 2: Telemetry Dashboard" };
resource rPString (303) { "Act 3: QuickDraw vs Bare Metal" };
resource rPString (304) { "Act 4: Demoscene (320 mode)" };
resource rPString (305) { "Autoplay" };
resource rPString (401) { "Music On/Off" };

/* ---- About box ---------------------------------------------------------- */
resource rAlertString (1) {
    "52/"
    "Rosetta v3.0.0 \$A5 Christmas 2026\n\n"
    "A 640-mode S16 application, a floating NDA and a User Tool "
    "(TOOL061), assembled by asmiigs, linked by linkiigs, resources by "
    "reziigs and the 800K disk by diskiigs.\n\n"
    "Carol of the Bells: six Ensoniq DOC voices.\n"
    "/^#0"
};

resource rVersion (1) { { $3, $0, $0, $A0, $00 }, 0,
    "Rosetta Christmas 2026", "100% Rosetta v3 toolchain" };
resource rComment (1) { "Built only with Rosetta v3: asmiigs, linkiigs, reziigs, diskiigs." };

#include "xmasicon.r"
