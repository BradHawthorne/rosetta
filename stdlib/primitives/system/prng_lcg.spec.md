# prim.system.prng_lcg - CANONICAL SPEC (kernel / linear-congruential PRNG)

TAGS: {level: kernel, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A minimal linear-congruential pseudo-random number generator: maintain a 16-bit seed, and on each call replace it with seed' = (A * seed + C) mod 2^16, returning the new seed (its high byte is typically used as the random value). Here A = 769 and C = 1. Because the IIgs lacks a hardware multiply convenient in this path, the multiply by 769 is decomposed into a sequence of shifts-and-adds (769 = 512 + 256 + 1; the code stages seed*256, +seed*512, +seed, then +seed*4+1 to reach the constant), an arithmetic-identity expansion that computes the LCG step using only shifts and adds.

The generator is seeded once (from a real-time or boot source) and stepped per draw; consumers take the high byte (or mask it) for a bounded random value -- e.g. a random node number in a range, or a random backoff interval masked by a congestion window.

## DATA MODEL
- a 16-bit seed (the only state).
- the multiplier A and increment C (here 769, 1) -- the LCG constants.
- the shift-and-add decomposition of the multiply (the constant determines the staged adds).

## INVARIANTS
- STATE IS ONE 16-BIT SEED, STEPPED IN PLACE: each call reads the seed, computes A*seed+C mod 2^16, writes it back, returns it. No other state. Re-seeding resets the sequence; not stepping repeats a value.
- THE MULTIPLY IS A SHIFT-AND-ADD DECOMPOSITION OF THE CONSTANT: A is expanded into powers of two plus the residual (769 = 1 + 256 + 512) so the step uses only shifts and adds -- the exact stages are determined by A. Changing A means re-deriving the stages.
- MOD 2^16 IS FREE (16-BIT WRAP): the modulus is the natural 16-bit overflow; no explicit reduction.
- THE HIGH BYTE IS THE USABLE OUTPUT: LCG low bits have short periods; consumers take the HIGH byte of the new seed (and mask/range it) for better-distributed values. (NewNode uses seed+1; backoff masks seed+1.)
- NOT CRYPTOGRAPHIC, ADEQUATE FOR JITTER: this is a jitter/spread source (backoff randomization, address spreading), not a secure RNG; its statistical quality is sufficient for de-correlating retries, no more.
- SEED FROM A LIVE SOURCE: seed it from a real-time/boot-varying value so two machines do not produce the same sequence (else two nodes pick the same backoff / address and never de-correlate).

## EVIDENCE
Random (lap_includes.aii): `lda seed-1/and #$ff00` (seed*256) `pha`, `asl A` (seed*512) `adc 1,S` (=seed*768) `adc seed` (=seed*769) `sta 1,S`, then `lda seed/asl/asl` (seed*4) `adc 1,S` `inc A` (the +1) `sta seed` -- the staged shift-add of *769+1. Consumers: NewNode `jsr Random/lda seed+1/ora #128` (server node) / `and #127` (workstation); XmitPacket `jsr Random/.../lda seed+1/and lBackOff/and #$f` (masked random backoff).

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
