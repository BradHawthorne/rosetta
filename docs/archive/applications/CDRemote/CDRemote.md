# CDRemote - CD Player Remote Control NDA

## Overview

CDRemote is a New Desk Accessory (NDA) that provides remote control functionality for the AppleCD SC CD-ROM drive. Written by Don Brady, it offers a full-featured CD player interface accessible from any application through the Apple menu.

Key Features:
1. **Playback controls** - Stop, play, pause, eject
2. **Track navigation** - Skip forward/back, scan
3. **Audio channels** - Left/right channel control
4. **Repeat modes** - Loop, A-B repeat, shuffle
5. **Time display** - Elapsed/remaining time
6. **Background playback** - Continues when closed

## Version History

```
Version 1.0:
  01/18/88 - Alpha 1
  02/11/88 - Alpha 2
  02/17/88 - Converted to MAX
  03/21/88 - Alpha 4
  04/01/88 - Beta 1
  04/18/88 - Final 1.0

Version 1.1:
  07/26/88 - Added CDBusy flag
  09/01/88 - Added FlashMenuBar for keys

Version 1.2:
  12/02/88 - Changes for new CD Driver
  04/13/89 - Changed to RunQueueTask

Version 1.3:
  11/01/90 - Bug fix #60966
  01/23/91 - Window visibility fix
```

## Button IDs

```
Playback Controls:
  bStop    = 0  - Stop playback
  bPlay    = 1  - Start playing
  bPause   = 2  - Pause/resume
  bEject   = 3  - Eject disc

Track Navigation:
  bSkipR   = 4  - Skip to previous track
  bSkipF   = 5  - Skip to next track
  bScanR   = 6  - Scan backward
  bScanF   = 7  - Scan forward

Audio Controls:
  bAudioL  = 8  - Left channel toggle
  bAudioR  = 9  - Right channel toggle

Mode Controls:
  bRepeat  = 10 - Loop repeat toggle
  bAB      = 11 - A-B repeat
  bShuffle = 12 - Shuffle play
  bTime    = 13 - Time display mode
```

## Operating Modes

```
CDMode Values:
  mdStop    = 0 - Stopped
  mdPlay    = 1 - Playing
  mdPause   = 2 - Paused
  mdNoDisc  = 3 - No disc in drive
  mdNoDrive = 4 - No CD drive found
  mdNoAudio = 5 - Data disc (not audio)

CDPMode Values:
  mShuffle  = $01 - Shuffle play active
  mABRept   = $02 - A-B repeat active

ABMode Values:
  abOff     = 0 - A-B repeat off
  abSetA    = 1 - Setting point A
  abSetB    = 2 - Setting point B
  abOn      = 4 - A-B repeat active
```

## Audio Status

```
Audio Status Results:
  audioPlay     = $00 - Playing
  audioPause    = $01 - Paused
  audioMute     = $02 - Muted
  audioComplete = $03 - Play completed
  audioError    = $04 - Error occurred
  audioVoid     = $05 - No status
```

## Window Layout

```
Display Dimensions:
  nButton = 14   - Number of buttons
  nText   = 19   - Number of text images
  dhB     = 40   - Button width
  dvB     = 11   - Button height
  dhD     = 178  - Display width
  dvD     = 23   - Display height

Window Sizes:
  dhW1    = 198  - NDA window width
  dvW1    = 110  - NDA window height
  dhW2    = 300  - About window width
  dvW2    = 80   - About window height
```

## Error Codes

```
Initialization Errors:
  errNoRUBY  = $8000 - AppleCD SC not found
  errNoRevC  = $4000 - SCSI card needs upgrade
  errNoSCSI  = $2000 - SCSI card not found
  errNotP16  = $1000 - GS/OS required
```

## NDA Structure

```
NDA Header:
  - Open routine  - Create CD Remote window
  - Close routine - Close window, start background task
  - Action routine - Handle events
  - Init routine  - Initialize driver connection

  Period: 60 ticks (1 second)
  Event Mask: $014E
  Menu Text: "--CD Remote"
```

## Background Playback

```
System Task:
  - Runs when NDA window is closed
  - Continues CD playback in background
  - Monitors audio status
  - Advances to next track when complete
  - Tick count: 90 (1.5 seconds)
```

## Track Management

```
Track Data:
  CDTrack   - Current track (BCD)
  CDMinTrk  - First track number
  CDMaxTrk  - Last track number
  CDTrkCnt  - Total track count
  CurIndex  - Current index in TrackMap
  MaxIndex  - Last index in TrackMap
  TrackMap  - 100-byte track ordering

Time Data:
  CDMin/CDSec/CDFrame   - Track-relative time
  CDAMin/CDASec/CDAFrame - Absolute time
  CDATime - 200-byte absolute time table
```

## Random/Shuffle Play

```
RandomTrack Algorithm:
  1. Initialize RndMap with tracks 1-99 (BCD)
  2. Get random number 0-127
  3. Modulo by remaining count
  4. Swap selected track with last position
  5. Decrement count, return track

TrackMap:
  - Normal: Sequential track order
  - Shuffle: Randomized track order
  - Data tracks excluded
```

## A-B Repeat

```
A-B Repeat Operation:
  1. First press: Set point A (current time)
  2. Second press: Set point B (current time)
  3. Loop plays from A to B continuously
  4. Third press or track skip: Cancel

A-B Validation:
  - A must be before B
  - If A > B, swap points
  - If A = B, reset to off
```

## Hardware Interface

```
System Registers:
  keyModReg    = $E0C025 - Key modifier register
  openAppleKey = $80     - Open-Apple key bit

CD Commands:
  APlayTrack  - Start playing track
  AStopTrack  - Set stop address
  APause      - Pause/resume
  AEject      - Eject disc
  AScanF/R    - Scan forward/reverse
  AReadQ      - Read Q-subcode (time)
  AStatus     - Get audio status
  ATOCTrack   - Read TOC tracks
  ATOCTime    - Read TOC times
```

## Files

| File | Description |
|------|-------------|
| CDRemote.aii | Main NDA implementation |
| CDRemote.equ | Button and mode constants |
| draw.aii | Graphics drawing routines |
| draw.equ | Drawing constants |
| GSOSDriver.aii | GS/OS driver interface |
| spdriver.aii | SmartPort driver interface |
| cdremote.make | Build script |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Desk Manager | NDA hosting |
| SCSI Manager | CD-ROM communication |
| Window Manager | Remote control window |
| QuickDraw | Button graphics |
| Event Manager | User input |
| Run Queue | Background playback |
