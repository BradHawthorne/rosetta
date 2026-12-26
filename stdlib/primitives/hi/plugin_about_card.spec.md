# prim.hi.plugin_about_card — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.plugin_about_card`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Render an 'about / credits' card for a plug-in from its declared metadata, with the plug-in given the option to supply its OWN help content -- the host-rendered plug-in info box (delegate-else-resource-fallback).

## ALGORITHM
Open a modal window sized to the screen resolution (a 320 rect vs a 640 rect). Always add an OK button. Then: if it is the HOST's own about, attach the host's help-text control; ELSE (a plug-in's about) LoadResource the plug-in's rIcon + rCDEVFlags (the FlagsRec carrying name/author/versStr) and: if the plug-in set wantAbout, send it the AboutCDEV message (passing the about window) so the plug-in builds its OWN help controls; else build controls from the plug-in's rControlList(2) resource (the about-specific control list). The update proc (DrawAbout) paints the card: a horizontal rule, the icon top-left, then the CENTERED name, the word 'by', the centered author, and a RIGHT-justified version string -- all centered within the resolution-derived card width; for the host's own about the metadata strings are skipped (its help text is a control). Run DoModalWindow(update=DrawAbout) until the OK control (1000). On-demand load Font Mgr + TextEdit for the help text (shared_toolset_refload) and suppress one palette deactivate (IgnoreOneDeactivate) so the card inherits the group palette.

## DATA MODEL
FlagsRec mirror (TheAboutFlags): aflagName[16], aflagAuthor[33], aflagVersionStr[9], dataRect, machine/version bytes -- loaded via LoadResource(rCDevFlags,1)+HandToPtr. Icon via LoadResource(rIcon,1)+HLock -> TheAboutIcon. Controls: OK (NewControl2 aboutItems), then {host help text (myabout) | AboutCDEV-built | rControlList(2)}. DoModalWindow(update=DrawAbout) until result==1000. Card rect: 320 = x 12..306 / 640 = x 172..464, y 25..190.

## INVARIANTS
- PLUG-IN-DELEGATE ELSE RESOURCE-FALLBACK: a wantAbout plug-in builds its own about content (AboutCDEV); otherwise the host builds it from the plug-in's rControlList(2) -- the host never hard-codes plug-in content. [channel: output]
- METADATA FROM THE FLAGS RESOURCE: name/author/version are read from the plug-in's rCDEVFlags, not guessed; a failed flags load anticipates trouble (sentinel $FFFF in TheAboutFlags) and skips the plug-in build. [channel: errcode-value]
- RESOLUTION-SIZED CARD: the window + the string centering derive from the 320/640 card rect (GetMasterSCB). [channel: output]
- MODAL UNTIL OK: the card is a DoModalWindow loop dismissed only by the OK control (result 1000). [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
CtlPanel.aii DoAboutBox (ourAboutFlag; NewWindow 320/640 aboutRect; OK NewControl2 #aboutItems; ourAbout -> help-text control #myabout; else LoadResource rCDevFlags -> TheAboutFlags + rIcon -> TheAboutIcon; wantAbout -> CallTheTopCDev AboutCDEV; else NewControl2 rControlList(2); DoModalWindow #DrawAbout until 1000; GetExtraTools/ReleaseExtraTools; IgnoreOneDeactivate), DrawAbout (SetPenSize/MoveTo/LineTo rule; DrawIcon top-left; centered aflagName/byStr/aflagAuthor via Center; right-justified aflagVersionStr; skip strings for ourAbout). aboutItems/Okay/myabout templates.

## PROVENANCE
David A. Lyons (26-Feb-91 About box + VersionString from rVersion; 7-Apr-91 WaitCursor/InitCursor; 7-Feb-92 GetExtraTools). occ. 1 (NEW; CONSUMES cdev_host_contract AboutCDEV + shared_toolset_refload).
