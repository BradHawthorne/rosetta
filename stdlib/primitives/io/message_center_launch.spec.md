# prim.io.message_center_launch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.message_center_launch`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
When the Finder launches an app on a double-clicked document (or a print request), it deposits a message in the GS/OS Message Center BEFORE the app runs. The app, at startup, RETRIEVES it: (1) allocate a small handle, MessageCenter(getMessage, messageType=$0011, handle) — _ToolErr=0 means a message was waiting. (2) Read the VERB (the message's first word): 0 = open the documents, nonzero = a print request (Teach can't print-from-Finder, so it alerts). (3) Walk the embedded filename list: a sequence of entries, each a WORD length followed by that many bytes of a C1-style filename; a zero-length word terminates. For each name: find a free window slot, validate the file's type (must be a Teach/Text/APWSource file), open a window and load the doc. (4) CLEAN UP the message so no later app re-reads it: MessageCenter(deleteMessage, ...) for both the fileInfo and the $0011 message. The whole thing returns whether a launch-doc message was present — the app falls back to opening a blank untitled window only if NOT(LaunchDoc).

## DATA MODEL
MyMessageRec {messageNext:MessageRecHndl; messageType:word; messageData {verb:word; fileNames: packed bytes}}. The filename list inside messageData is a self-terminating run of {len:word; bytes[len]} entries (a zero len ends it). messageType $0011 = the open/print launch message. The retrieved bytes are C1-format names (length-word-prefixed), passed to GetFileInfoGS to validate type.

## INVARIANTS
- getMessage's _ToolErr is the PRESENCE test — _ToolErr=0 means a message exists; the app must not assume a launch-doc on a cold open.
- The verb gates open vs print — a nonzero verb is NOT an open; treating it as open would launch documents the Finder asked to print.
- The filename walk is length-prefixed and zero-terminated by a zero length word — walking past the zero, or assuming a fixed count, reads garbage.
- The retrieved names are C1 (word-len-prefixed), not pascal — feeding them to a pstring API without conversion mis-reads the length.
- The message MUST be deleted after consumption (both the fileInfo and the $0011 entry) or a subsequent app/launch re-reads stale launch state — the 25-Nov-91 DAL fix adds the second delete.
- Each file is type-validated (Teach/Text/APWSource) before opening — launching an arbitrary double-clicked file type is rejected with an alert, not opened blindly.

## EVIDENCE
uWindow.inc.p LaunchDoc: theMessage := MyMessageRecHndl(NewHandle(10,...)); MessageCenter(getMessage,$0011,MessageRecHndl(theMessage)); GotMessage := (_ToolErr=0); if theMessage^^.messageData.verb<>0 then alert(no print); while not done walk WordPtr(...filenames+offset)^ length-prefixed entries -> ExtractFilename -> GetFileInfoGS type-check -> NewWindow2 + PutFileIntoWindow; MessageCenter(deleteMessage,fileInfoType,NIL); MessageCenter(deleteMessage,$0011,NIL). SetUpWindows: if Not(LaunchDoc) then DoNewWindow. Recognized as a UNIQUE structural protocol (the Finder<->app launch handshake) not present in any prior entry.

## PROVENANCE
GS/OS 6.0.1 Teach uWindow.inc.p LaunchDoc — Apple, DAL (second delete 25-Nov-91). occ. 1.

## SIGNATURE
LaunchDoc: theMessage := NewHandle(...); MessageCenter(getMessage,$0011,theMessage); GotMessage := (_ToolErr=0); if GotMessage then { verb-check (0=open, else complain no-print-from-Finder); walk a length-prefixed filename list (word-len + C1-string each), open a window per file; } MessageCenter(deleteMessage,fileInfoType,nil); MessageCenter(deleteMessage,$0011,nil).
