# prim.io.afp_login_uam_negotiate — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.afp_login_uam_negotiate`
**TAGS:** `{level: io, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Phase 1 (capability discovery): cSPGetStatus -> FPGetSrvrInfo reply, which is a self-describing blob with WORD OFFSETS (MachType/Ver/UAM/Icon) to length-COUNTED Pascal-string lists. Subtract the 10-byte reply header, read the count byte, then walk `pos += data[pos]+1` over each string. Reject unless 'AFPVersion 2.0' appears (WrongVersion); within that version, scan the UAM list and set capability flags GuestLoginOK / ClearTxtOK / RandExOK by upstrcmp against the three known UAM names. Phase 2 (login by negotiated UAM): build a Login command packet = AFPVersion-string + UAM-string + (for Guest: nothing; for Cleartxt: username + 8-byte null-padded password, with odd-address zero padding; for RandEx: username only). Issue cFILogin2. If the reply is LoginContinue, the server returned an 8-byte random number: run DES(password-as-key, randnum) and send the 8-byte ciphertext back in a FILoginCont packet keyed by the returned session ID. The result (0 / already-logged-in / auth-error) drives the dialog (move cursor to the bad field by errcode).

## DATA MODEL
FPGetSrvrInfoOutput {MachTypeOffset, VerOffset, UAMOffset, IconOffset, Flags (word, SwapInt'd; ChangePasswordBit), data[350]} - offsets are big-endian (SwapInt). LoginInput {command, data[...]} packed Pascal strings. LoginOutput {ID:int, RandNum[8]}. LoginCont {command, null, ID:int, EncryptedValue[8]}. UAM names: 'AFPVersion 2.0','No User Authent'(Guest),'Cleartxt passwrd','Randnum exchange'.

## INVARIANTS
- FPGetSrvrInfo offsets are big-endian -> SwapInt before use; subtract 10 (the reply header) to make them relative to data[].
- String lists are length-COUNTED then length-PREFIXED: read count, then walk pos += data[pos]+1.
- UAM selection precedence: prefer RandEx (encrypted) over Cleartxt; Guest only if the box is selected AND GuestLoginOK.
- RandEx auth = challenge/response: never send the password; send DES(password-key, server-randnum). The session ID from the FILogin2 reply keys the FILoginCont.
- Cleartxt packets must zero-pad the password field to 8 and zero-pad odd packet addresses (AFP alignment).
- The Flags word's ChangePasswordBit gates whether the Set-Password UI is offered.

## EVIDENCE
Dialog1.c Get_Server_Info (offset-counted version/UAM walk), Do_Login (UAM-branched packet build + LoginContinue->DES->FILoginCont), the 4 UAM-name string constants; ASPDefs.h LoginOutput.RandNum[8] / LoginCont.EncryptedValue[8]; the SwapInt(Flags)&ChangePasswordBit gate in CreateFirstDialog.

## PROVENANCE
Scott Kuechle (CDEV+AFP/ASP client), Michael V. Stein/MSD, David A. Lyons (DAL), G. Branche (GAB), David Su/tde/Rick Hoiberg/srk (DES kernel, Paramis Corp + Apple 1986-91). MODE-S owned-redrawn. occ. 1.
