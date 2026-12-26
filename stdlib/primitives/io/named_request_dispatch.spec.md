# prim.io.named_request_dispatch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.named_request_dispatch`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Register a NAMED handler with the Tool Locator so this program can be asked -- by the Finder, by the system, by a hotkey, or by ITSELF -- to open a document/panel: an inter-app + intra-app request-dispatch face with accept/decline semantics. (This is the request-proc the cdev_host_contract spec references but never separately distilled.)

## ALGORITHM
INSTALL: stamp the program's live MemoryID (MMStartUp -> HexIt) into a reserved slot of a tilde-delimited request-proc NAME ('Apple~Control Panel~xxxx~') so multiple copies are distinguishable, then AcceptRequests(name, myMemID, procPtr). REMOVE: AcceptRequests(name, myMemID, NIL). The PROC (callee-pops 10 bytes; stack = {result-word-out, requestCode, dataInPtr, dataOutPtr, RTL}): linear-scan a request-code table whose FIRST entry $7777 is the catch-all -> the never-claim handler; jsr the matched handler; each handler returns CLC=didn't-handle / SEC=handled; ROR that carry into bit15 of the result word (the system's accept flag). Handled codes mix a PRIVATE namespace (cpOpenCDev $9000, cpOpenControlPanels $9001, internalOpenCDev $9900) with SYSTEM-published codes (finderSaysBeforeOpen $0104, systemSaysMenuKey $0F01). FINDER OPEN: finderSaysBeforeOpen's dataIn = {pCount, pathname, zoom-rect, filetype, auxtype, modifiers, finder-icon, printFlag}; claim iff filetype==CDEV($C7) AND printFlag==0 (open, not print). HOTKEY: systemSaysMenuKey's dataIn = the keyDown task record; claim iff key==Escape AND modifiers==(apple+shift) excluding ctrl/option. OUTBOUND/SELF: a panel is opened by SendRequest(internalOpenCDev) to the program's OWN memoryID (how=$8002 send-to-name-stop-after-acceptance) -- so the list-click and the open machinery are decoupled and the SAME code serves external openers; 'show the CDevs folder' is SendRequest(tellFinderOpenWindow) to 'Apple~Finder~'.

## DATA MODEL
AcceptRequests $1E01 / SendRequest $1D01; name = a tilde-delimited Pascal string with a memID-hex slot (ReqProcHexID). request-code table = {code:word, handlerAddr:word} pairs, $7777 catch-all first; result word bit15 = accept. Finder dataIn offsets: oPathname=2, oSmallRect(zoom)=6, oFiletype=10, oAuxtype=12, oFinderModifiers=16, oFinderIconHandle=18, oPrintFlag=22.

## INVARIANTS
- ACCEPT/DECLINE BY CARRY: a handler SEC claims the request (bit15 set), CLC passes it on; the $7777 catch-all decliner guarantees unknown codes are never falsely claimed. [channel: errcode-value (accept bit)]
- NAME UNIQUIFIED BY MEMORY-ID: the proc name embeds the live MemoryID hex so multiple instances coexist without colliding on the registered name. [channel: record-layout (name)]
- REQUEST PROC CALLEE-POPS 10 BYTES: it cleans its 4 params and leaves the result word (the Tool-Locator request-proc ABI). [channel: side-effect (stack)]
- SELF-REQUEST IS THE OPEN PATH: opening a panel is a SendRequest to own memoryID, decoupling the UI gesture from the open machinery so external openers reuse it. [channel: side-effect]
- TYPE+PRINTFLAG GATE: a Finder open is claimed only for the owned filetype AND only when printFlag==0 (Open, never Print). [channel: output]

## IMPROVEMENT
none

## EVIDENCE
CtlPanel.aii InstallRequestProc (MMStartUp+HexIt -> ReqProcHexID; AcceptRequests #ReqProcName), RemoveRequestProc (NIL proc), CtlPanelRequestProc (@requestTable $7777 catch-all + finderSaysBeforeOpen/internalOpenCDev/cpOpenCDev/systemSaysMenuKey/cpOpenControlPanels; ror <@Result; clean @InputSize=10), @handleBeforeOpen (cmp #CDevFileType + oPrintFlag check; the dataIn struct), @handleMenuKey + SpecialEventHandling (Escape + $0300 apple+shift, exclude $1300 ctrl/option), OpenMyself (OpenNDA + HiliteMenu first menu), OpenCDevNumberA (SendRequest internalOpenCDev to own MMStartUp id, how $8002), TryFinderWindow (SendRequest tellFinderOpenWindow $8002 to 'Apple~Finder~', path '*:System:CDevs'). equates cpOpenCDev $9000 / cpOpenControlPanels $9001 / internalOpenCDev $9900 / systemSaysMenuKey $0F01 / finderSaysBeforeOpen $0104.

## PROVENANCE
David A. Lyons (3-Mar-91 Apple-ESC hotkey; 7-Apr-91 -> Apple-Shift-ESC to avoid Installer/Platinum-Paint conflict; 29-Jul-92 + 3-Sep-92 the internalOpenCDev fix). occ. 1 (NEW; 2nd witness of the request-proc registration in desktop_app_shell -> merge hint).
