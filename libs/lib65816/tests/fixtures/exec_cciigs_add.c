/* exec_cciigs_add.c — cciigs end-to-end exec fixture + int->long arg-widening guard.
 *
 * Compiled by cciigs, concatenated with a wrapper.s that JSLs to main and STPs,
 * then assembled by asmiigs into a multi-segment OMF the bridge test runs.
 *
 * Guards the int->long argument-widening bug: cciigs sizes a call arg by the
 * ARGUMENT's type, not the prototype's param type, so a bare int passed to a
 * `long` param pushes 2 bytes where the callee reserves 4 and reads the high word
 * off the stack. We pass the NEGATIVE int literal -8: only correct widening
 * SIGN-extends it to the full long -8 (0xFFFFFFF8), so `a == -8L` is true and r =
 * 0x600D. With the bug the high word is zero/garbage (never the correct 0xFFFF), so
 * a != -8L and r = 0x0BAD — robust regardless of stack init. The compare keeps the
 * test dependent on the WIDENING alone (no long shift/add). Bridge asserts r == 0x600D.
 */

int r;

int check(long a) {
    return (a == -8L) ? 0x600D : 0x0BAD;
}

int main(void) {
    r = check(-8);          /* -8 (int) must reach `check` as the long -8 */
    return 0;
}
