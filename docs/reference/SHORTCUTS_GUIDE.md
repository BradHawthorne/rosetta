# Apple IIGS System 6.0.1 — Keyboard Shortcuts and Tips

## Overview

| Property | Value |
|----------|-------|
| Origin | Apple IIGS System 6.0.1 end-user read-me (`Shortcuts.text`, from the development source tree at `ToolBoxMisc/ReadMeFiles/`) |
| Category | User documentation |
| Version | System 6.0.1 |
| Scope | Startup, Finder, text editing, dialogs, control panels, and desk-accessory key commands |

This guide collects the keyboard shortcuts and usage tips that Apple documented for everyday
operation of the System 6.0.1 desktop. Each key combination and its resulting action is a plain
behavioral fact of the software; the groupings and the surrounding explanations below are our own.

## System Startup Options

Hold these keys while the machine boots:

| Key | Action |
|-----|--------|
| `8` | Boot into ProDOS 8 instead of GS/OS |
| `Shift` (hold) | Skip loading of non-system Inits and desk accessories |
| `Command` (hold) | Ignore the startup application configured by SetStart |

**Holding Shift** is the recovery path when a misbehaving Init or desk accessory prevents a normal
boot. It suppresses the non-system Inits kept in the System.Setup folder and every desk accessory in
the Desk.Accs folder, letting the system come up so the offending file can be removed once the Finder
appears.

**Holding Command** overrides whatever launch application SetStart has been set to. When the SetStart
boot icon appears, the system draws a red X through it to confirm the keypress was recognized and the
startup override took effect; Command can be released at that point. The Finder then comes up in place
of the configured startup application.

## Finder Shortcuts

### Keyboard Navigation

| Key | Action |
|-----|--------|
| Arrow keys | Move the selection between icons |
| `Tab` | Select the next icon in alphabetical order |
| `Shift-Tab` | Select the previous icon in alphabetical order |
| `Esc` | Deselect desktop icons and move focus to the front window |
| `Command-Esc` | Deselect the window's icons and move focus to the desktop |
| `Command-Shift-Up Arrow` | Equivalent to Command-Esc |

The Finder keeps a selection ready for the keyboard without any keypress: inserting a disk
automatically selects that disk's icon, and closing a window automatically selects the icon of the
folder or disk that had enclosed it.

### Window Management

| Key | Action |
|-----|--------|
| `Command-Keypad-0` | Cycle forward through the open windows |
| `Command-Shift-Keypad-0` | Cycle through the open windows in reverse |
| `Command-W` | Close the front window (works even on System windows such as NDAs and Control Panels) |
| `Command-Option-W` | Close every open window |
| `Control-Command-W` | Close the front window with the Save Finder Info setting reversed |
| `Control-Command-Option-W` | Close every window with the Save Finder Info setting reversed |

Adding `Control` to either close command (`Command-W` or `Command-Option-W`) temporarily reverses the
Save Finder Info setting for that close, without changing the preference itself.

### File Operations

| Key | Action |
|-----|--------|
| `Command-Y` | Put Away the selection (also applies to disk icons) |
| `Command-Period` | Stop an Icon Info calculate, a Verify, or a Validate in progress |
| `Option-double-click` | Pick the application to open a single document this one time |
| `Option-Control-double-click` | Pick the application bound to a document's type from now on |

### Icon Info Window

| Key | Action |
|-----|--------|
| `I` | Toggle the Inactive checkbox |
| `L` | Toggle the Locked checkbox |
| `Command-K` | Trigger the calculate-icon control |
| `Command-1` through `Command-4` | Switch among the four info cards |

The four info cards are General, Where, Comment, and Access.

### Shut Down Dialog

| Key | Action |
|-----|--------|
| `S` | Choose Shut Down |
| `R` | Choose Restart |
| `Q` | Choose Quit |
| Up/Down arrows | Move the selection between buttons |

### Preferences Dialog

| Key | Action |
|-----|--------|
| `1`, `2`, `3`, `4` | Toggle the individual List Views checkboxes |
| `S`, `H`, `W`, `C` | Toggle the remaining preference settings |

### Initialize / Erase Disk Dialog

Inserting a disk that is formatted for a file system the machine cannot use raises an alert that
identifies the format as best it can and offers **Eject** or **Initialize**.

| Key | Action |
|-----|--------|
| `Command-Return` | Activate the Initialize button (or the Erase button, whichever the dialog shows) |
| `Option` + click Initialize | Offer to Erase the disk instead of fully initializing it |

Erasing is faster than initializing because the media is not physically reformatted, but the system
does not verify that every block is usable. Choose Erase over Initialize only when you are confident
the disk is already correctly formatted.

## Keyboard Navigation in Lists

Any List control drawn with a bold frame accepts keyboard selection, and some lists without a bold
frame behave the same way.

| Key | Action |
|-----|--------|
| Up/Down arrows | Move the selection through the list items |
| Type letters | Jump to the item that begins with the typed string |
| `Clear` or `Delete` | Reset the accumulated typed string immediately |

Type-to-select accumulates the characters into a single string, so successive keys must arrive within
roughly two-thirds of a second (~0.67 s) of each other to keep building the same match. Pausing longer
than that starts a fresh match on the next key; pressing `Clear` or `Delete` discards the current
string without waiting for the timeout.

## Text Editing Shortcuts

### Cursor Movement

| Key Combination | Action |
|-----------------|--------|
| `Command-Left Arrow` | Move one word to the left |
| `Command-Right Arrow` | Move one word to the right |
| `Option-Left Arrow` | Jump to the start of the line |
| `Option-Right Arrow` | Jump to the end of the line |
| `Command-Up Arrow` | Jump to the top of the page |
| `Command-Down Arrow` | Jump to the bottom of the page |
| `Option-Up Arrow` | Jump to the start of the document |
| `Option-Down Arrow` | Jump to the end of the document |

**Extending a selection:** hold `Shift` together with any movement above to select the spanned text
rather than only repositioning the insertion point.

### Editing Actions

| Key | Action |
|-----|--------|
| `Delete` or `Control-D` | Delete the character to the left (or the selection) |
| `Clear` | Delete the selection |
| `Control-F` | Delete the character to the right (or the selection) |
| `Control-Y` | Delete from the insertion point to the end of the line |
| `Control-X` | Cut |
| `Control-C` | Copy |
| `Control-V` | Paste |

### Mouse Selection

| Action | Result |
|--------|--------|
| Click | Reposition the insertion point |
| Drag | Select by character |
| Double-click | Select a word |
| Double-click + drag | Extend the selection a word at a time |
| Triple-click | Select a line |
| Triple-click + drag | Extend the selection a line at a time |

## Keyboard Translation

When keyboard translation is set to *Standard* in the General control panel, these dead-key
sequences compose accented characters:

| Key Combination | Result |
|-----------------|--------|
| `Option-e` + letter | Acute accent (´) over the letter |
| `` Option-` `` + letter | Grave accent (`` ` ``) over the letter |
| `Option-i` + letter | Circumflex (^) over the letter |
| `Option-n` + letter | Tilde (~) over the letter |

**Discovering characters:** open Video Keyboard from the Apple menu and hold Option (or Option-Shift)
to preview every special character the active layout can produce.

## Directory Dialog Shortcuts

### Navigation

| Key | Action |
|-----|--------|
| Type letters | Jump to the matching item |
| `Tab` | Switch between the edit line and the file list |
| `Command-Right Arrow` or `Command-Tab` | Move to the next disk |
| `Command-Left Arrow` | Move to the previous disk |
| `Command-Period` | Cancel |
| `Esc` or `Command-Up Arrow` | Close the folder (move up one level) |
| `Command-Esc`, `Command-D`, or `Command-Shift-Up Arrow` | Jump to the Disks level |
| `Command-O` or `Command-Down Arrow` | Open the selection |

### Path Navigation

Clicking the path triangle at the top of the dialog opens a pop-up menu listing the entire folder
hierarchy above the current location, letting you jump straight to any enclosing level.

## Tabbing Between Controls

In any dialog, Tab walks the keyboard focus through the targetable controls, and Command-Tab walks it
the other way.

| Key | Action |
|-----|--------|
| `Tab` | Move to the next targetable control |
| `Command-Tab` | Move to the previous targetable control |

## AlertWindow Dialogs

| Key | Action |
|-----|--------|
| `Esc` or `Command-Period` | Activate the Cancel button |
| `Return` | Activate the bold-outlined default button |
| Type first letter | Activate the button whose name starts with that letter |

## Font Selection Dialog

| Key | Action |
|-----|--------|
| `Tab` | Cycle among the font family, size list, and size box |
| `Command-P` | Toggle Plain |
| `Command-B` | Toggle Bold |
| `Command-I` | Toggle Italic |
| `Command-U` | Toggle Underline |
| `Command-O` | Toggle Outline |
| `Command-S` | Toggle Shadow |

## Control Panels

### Opening Control Panels

| Key | Action |
|-----|--------|
| `Command-Shift-Esc` | Open the Control Panels window |
| `Command-Option-Shift-Esc` | Open the System:CDevs folder in the Finder |
| `Option` + the Apple menu's **Control Panels** item | Open the System:CDevs folder in the Finder |
| `Option` + open | Close the main window once the panel has opened |

A Control Panel is just a CDev file. Double-clicking a CDev icon opens that panel even when the file
sits outside the System:CDevs folder, so a panel can be tried from anywhere in the Finder without
first moving it into place.

### Selecting and Opening Panels

Inside the Control Panels window, the icons respond to the keyboard the way a list does:

| Key | Action |
|-----|--------|
| Type letters / arrow keys | Select a Control Panel icon |
| `Return`, `Command-O`, or double-click | Open the selected panel (or panels) |
| `Command`-click an icon | Add or remove that icon from a multiple selection |
| `Shift`-click an icon | Select the whole range from the current selection to that icon |
| `Command-H` or `Command-?` | Activate the Help button |

### AppleShare Control Panel

| Key | Action |
|-----|--------|
| `Tab` | Cycle among the Zone list, Server list, and User Name field |
| `Command-G` | Select Guest |
| `Command-R` | Select Registered User |

### Sounds Control Panel

| Key | Action |
|-----|--------|
| `Return` | Replay the currently selected sound |

### Time Control Panel

| Key | Action |
|-----|--------|
| `Tab` | Switch between the Date and Time areas |
| Left/Right arrows | Move between fields |
| Up/Down arrows | Increment or decrement the current field |
| Type numbers | Enter a value directly |

## Desk Accessories

### Classic DA Menu (Command-Control-Esc)

| Key | Action |
|-----|--------|
| Type letter | Advance to the next item beginning with that letter |
| `Esc` | Jump to Quit |
| `Command-Up Arrow` | Page up |
| `Command-Down Arrow` | Page down |

### Calculator

| Key | Action |
|-----|--------|
| Keypad keys | Perform the corresponding calculator function |
| `H` | Toggle between decimal and hexadecimal |
| `Z` or the Zoom box | Show or hide the A-F keys |
| `Command-?` | Open the About box |
| `Command-C` or `Copy` | Copy the display to the Clipboard |
| `Command-X` or `Cut` | Copy the display and clear it |
| `Command-V` or `Paste` | Paste a number from the Clipboard |
| `/` then `=` | Compute the reciprocal |
| `=` (pressed again) | Repeat the last operation |

### Find File

| Key | Action |
|-----|--------|
| `Option` + the Find File button | Include invisible files in the search |
| `Esc` or `Command-Period` | Stop the search |
| `Command-F` | Open Find File (unless the active application claims the combination) |

## Archiver

| Key | Action |
|-----|--------|
| `?` | Activate the Identify button |
| `Right Arrow` | Activate the Device button |
| `Command-M` | Mark the selected files |
| `Command-U` | Unmark the selected files |

## Easy Access

Both Easy Access features below are available on the 1 MB Apple IIGS (ROM 3) out of the box, and on
ROM 1 machines once the **Special Aids: Easy Access** package has been installed.

Easy Access as a whole — Mouse Keys as well as Sticky Keys — requires an ADB keyboard, so neither
feature is available on an Apple IIe that has been upgraded to an Apple IIGS.

### Mouse Keys (Keyboard Mouse Control)

| Key | Action |
|-----|--------|
| `Command-Shift-Clear` | Turn keyboard mouse control on |
| `Clear` | Turn keyboard mouse control off |
| `5` | Click the mouse button |
| `1-4`, `6-9` | Move the pointer in one of the eight directions |
| `*` + a digit (1-9) | Set the movement increment |
| `*1` (or `**`) | Return the movement increment to normal |
| `0` | Lock the mouse button down |
| `.` (period) | Release the locked mouse button |

### Sticky Keys

| Action | Result |
|--------|--------|
| Press `Shift` five times | Toggle Sticky Keys on or off |
| Press a modifier once | Apply the modifier to the next keypress |
| Press a modifier twice | Lock the modifier on |
| Press a modifier three times | Unlock the modifier |
| Press a modifier together with a key | Turn Sticky Keys off |

## EasyMount

When the EasyMount Finder extension is installed, a **Make Alias...** command appears in the Extras
menu. Select any disk, folder, or application icon, choose Make Alias..., and EasyMount asks where to
save the resulting EasyMount document.

Double-clicking an EasyMount document opens the original item it points to — it opens the disk window,
opens the folder window, or launches the application. If that original is a shared disk or lives on
one, EasyMount connects to the shared disk first; a **Connect as** dialog appears only when a password
is required but not already recorded (`Command-G` and `Command-R` pick the Guest and Registered User
buttons there).

The modifier keys below adjust how an alias opens:

| Key | Action |
|-----|--------|
| `Option` + double-click an alias | Force the "Connect as" dialog to appear even when the password is already recorded |
| `Control` + double-click an alias | Open the item without opening its disk or folder window |

## Provenance and basis

These are behavioral facts about the System 6.0.1 user experience — keyboard shortcuts, dialog
behaviors, and user-facing feature changes — from long-abandoned Apple IIgs system software
(~1986–1993), recorded here with honored attribution to Apple's development-era user documentation.
The wording and organization are our own.

---

*Documentation Version: 1.0*
*Last Updated: 2026-07-14*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "SHORTCUTS_GUIDE",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "finder_shortcuts": "complete",
    "text_editing": "complete",
    "control_panels": "complete",
    "desk_accessories": "complete",
    "easy_access": "complete",
    "source_correlation": "verified"
  }
}
```
