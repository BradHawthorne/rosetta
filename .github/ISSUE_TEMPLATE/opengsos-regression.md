---
name: OpenGSOS 6.0.1 regression report
about: Report a regression where a Rosetta-built OpenGSOS 6.0.1 behaves differently from shipped GS/OS 6.0.1
title: "[regression] "
labels: ["regression", "opengsos"]
---

Thanks for testing OpenGSOS 6.0.1! Regression reports feed directly
into our automated test corpus (see
`scripts/differential/README.md` §"Adding a community-reported
regression fixture"). Each reproducible report becomes a permanent
CI gate once we land a fix.

## OpenGSOS build info

- Version / release tag: <!-- e.g. opengsos-0.3.2 or git sha -->
- Emulator used: <!-- GSplus, KEGS, MAME, Sweet16, real hardware -->
- Emulator version:
- Host OS:

## Regression description

**What worked on shipped GS/OS 6.0.1:**
<!-- one-sentence description of the expected behavior -->

**What breaks on this OpenGSOS build:**
<!-- observed behavior, ideally with screen output or error codes -->

## Minimal reproduction

**Software triggering the regression:**
<!-- app name, version, publisher, year if known -->

**Steps to reproduce:**
1.
2.
3.

**Expected result (per shipped GS/OS):**

**Actual result (on OpenGSOS):**

## Diagnostic data

- [ ] Screen capture or screenshot attached
- [ ] Disk image of the failing software available for sharing?
  - [ ] Yes, attached / linked
  - [ ] Yes, can share privately (license-restricted)
  - [ ] No, but here's what I can share:
- [ ] Memory dump, crash log, or emulator trace attached?

## Recent OpenGSOS changelog bisection (optional)

If you've narrowed which Improvement introduced the regression, note
it here. The OpenGSOS changelog tags every Improvement; a bisect
pointer accelerates our fix cycle substantially.

- Last known good release:
- First broken release:
- Suspect Improvement tag(s):

## Classification hint

Which kind of regression does this look like?

- [ ] **Feature regression** — a documented capability no longer works
- [ ] **Mechanics regression** — function still works but something moved / timing changed / address changed
- [ ] **Logic regression** — same function, different side effects / error codes / register state
- [ ] **Not sure** (that's fine; we'll classify during triage)

See `docs/design/CLOSED_LOOP_METHODOLOGY.md` §Leg 7 for definitions.

## Anything else

<!-- License considerations for the software, notes on environment, other context -->
