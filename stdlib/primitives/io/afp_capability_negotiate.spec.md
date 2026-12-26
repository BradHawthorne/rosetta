# prim.io.afp_capability_negotiate — CANONICAL SPEC (the AFP/ASP server-capability + auth-method negotiation handshake)

**CANONICAL PRIMITIVE:** prim.io.afp_capability_negotiate
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 net-boot Logon (Logon.Main GetSPStatus/CheckUAM/UserAuth/ContLogin). Owned-redrawn. How a client logs onto a network file server by first DISCOVERING the server's supported protocol versions + authentication methods from a status reply, choosing a mutually-supported method, and running the matching (possibly challenge-response) login. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

1. STATUS QUERY: send a GetStatus request (ASP SPGetStatus) to the server's address (resolved by NBP, see below). The reply is a self-describing block: a header of OFFSETS to (a) a list of VERSION strings, (b) a list of UAM (User Authentication Method) strings, each list being a count-prefixed array of Pascal strings.
2. VERSION CHECK: walk the version-string list (count, then NextStr-advanced P-strings) doing a case-insensitive CompareStr against the version this client speaks; if no match -> 'incompatible version' error. This is a string-list-membership search (the reply offset gives the list base).
3. UAM SELECT (the auth ladder): CheckUAM(name) walks the UAM-string list the same way. Try the methods in PREFERENCE order: if the user wants guest -> require 'No User Authent'; else try 'Randnum exchange' (the DES challenge method) first, fall back to 'Cleartxt passwrd', and if neither is offered -> 'cannot use this server'. Record which method won (a flag).
4. LOGIN PACKET BUILD: marshal the login packet = the chosen UAM string + the username (+ for cleartxt, the 8-byte password appended; the packet is padded to even). Send FILogin/FILogin2 (the GS/OS variant also carries the server + zone names).
5. CHALLENGE (Randnum only): the server replies 'ContLogin' (error code 4) with a LoginID + an 8-byte RANDOM challenge. The client DES-encrypts the challenge under the (padded) password (des_block_cipher) and sends ContLogin with the encrypted response. Success = logged in.
6. ERROR LADDER: a rich LogErr table maps the login result to user action: ContLogin(4)->step 5, AlreadyLoggedOn($13)->offer volume list, BadPassword($15)->retry, BadUser($16)->retry, ServerGoingDown($17)/NotResponding($3)->find another server, NoSession(2)->retry up to 4x then 'too many users', TooManySessions(1)->abort.

The server address comes from NBP (Name Binding Protocol): look up '=:AFPServer@zone' tuples (FindServers), optionally enumerate ZONES first (ZIPGetZoneList / GetMyZone) and let the user pick a zone, then a server, via the console list UI.

## DATA MODEL

- the GetStatus reply: {... offset-to-version-list(W), offset-to-UAM-list(W), ...}; each list = count(B) then count Pascal strings.
- the auth state: {UserAuthFlag (which UAM), AuthFlag (guest?), the chosen UAM string, the username, the 8-byte password}.
- the login parm block (FILogin2): {syncFlag, cmd($38), result, session out, packet ptr/len, server-name ptr, zone-name ptr}.
- the ContLogin reply: {LoginID(W), 8-byte challenge}.

## INVARIANTS

- capability discovery PRECEDES auth: the client never assumes a version/method; it reads the server's advertised lists and intersects with its own.
- the UAM ladder is PREFERENCE-ORDERED (Randnum > Cleartxt > guest), most-secure-first; the first mutually-supported method wins.
- the challenge response is a DES of the server's random under the password — the password NEVER crosses the wire in the Randnum method (only the DES output does).
- the login is TWO-PHASE for Randnum: initial login returns ContLogin(4) + challenge; the second call carries the response. Error 4 is a CONTINUE, not a failure.
- the error ladder distinguishes retry-here / find-another-server / abort; a transient (NoSession) retries a bounded number of times before escalating.
- the version/UAM strings are matched case-INSENSITIVE (CompareStr flag 0).

## EVIDENCE

Logon.Main: GetSPStatus -> ReplyBuff offsets (+3/+2 version list, +5/+4 UAM list); GetVersStg's CompareStr-against-LogonStr loop with NextStr; CheckUAM's identical string-list walk; UserAuth's RanExch-then-ClrText ladder + UserAuthFlag; the @UA4 password append for cleartxt; the FILogin2 ($38) build with FSName/ZoneName ptrs; ContLogin reading ReplyBuff (LoginID) + ReplyBuff+2 (the DES key/challenge) into DesParms then 'jsr DES' then ATCall ContLogPl; the LogErr1..7 error ladder (the $13/$15/$16/$17/2/3/1 dispositions). FindServers/NBP LkupPl + the ZIPGetZoneList zone enumeration.

## PROVENANCE
Mark Day (MSD), Richard B. Hoiberg (RBH), Greg Seitz, David A. Lyons (DAL), David Su (DES); Apple 1983-1993. Owned-redrawn; DES against public FIPS-46; no Apple bytes copied. occ. 1.
