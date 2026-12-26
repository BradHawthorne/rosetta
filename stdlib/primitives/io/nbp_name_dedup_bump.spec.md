# prim.io.nbp_name_dedup_bump — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.nbp_name_dedup_bump`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1 SetupFiles). No Apple code copied.

**TAGS:** `{level: structural, form: spec-only}` · domain `io`

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. Register an entity name on the network and, on a
**name-already-exists** error, **append/increment a numeric suffix and retry until it registers** — the
self-deconflicting name client. (ATResponder `RegAgain`/`BumpName`/`ConcatName`.)

- **Concat the entity name** (`ConcatName`): build `username` + the fixed `'Apple IIgs':'*'` type:zone structure
  with the embedded Pascal length bytes (`name:type@zone` form).
- **Register asynchronously** (`RegisterName`) with the completion = `RegAgain`.
- **On the duplicate-name error** (`RegResult == $0402`): `BumpName` appends or increments a **decimal** numeric
  suffix at the end of the user name (BCD `sed` add-1, two-digit, with a `'>'`-bracket flag so re-bumps edit the
  number in place rather than appending forever), rebuild the entity name, and re-register. Other errors just exit.
- **Roll-over guard**: when the suffix passes 99 (`BumpTooFar`), give up (do not corrupt the name).

**INVARIANTS (full):**
- (i1) **Retry ONLY on the duplicate-name code** (`$0402`); any other RegisterName error exits without bumping.
- (i2) **The suffix is edited in place on re-bump** — a `BracFlag` records that a `'>'`/number was already appended,
  so the second collision increments the existing number rather than appending a new one (no unbounded growth).
- (i3) **Decimal (BCD) increment** — `sed`/`adc #1`/`cld`, two ASCII digits; bounded at 99 then abort (i did not
  roll into a third digit — the 0.21B fix that fixed a crash past 99).
- (i4) **RealLength is captured before bumping** so each retry starts from the original name, not the already-
  bumped one.

**LAYER-2 impl `{structural, spec-only}`** — `io/nbp_name_dedup_bump.spec.md`. Cross-ref `nbp_name_binding`
(the register call) — this entry is the DEDUP-RETRY wrapper, distinct from the bare register.

**PROVENANCE:** Tim Harrington (TGH, 1988), Apple 1988.

---

## PROVENANCE
SetupFiles - Branche/Turner/Harrington/Day/Seitz (Apple 1986-92). Owned-redrawn.
