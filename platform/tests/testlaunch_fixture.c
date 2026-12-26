/* Ledger TST-24 fixture: imports rosetta_testlaunch_fixture_dll, which is built
 * into a separate directory.  Run with that directory off PATH, the loader
 * cannot start it; with it on PATH it exits 0 (the control). */
__declspec(dllimport) int rosetta_testlaunch_fixture_value(void);
int main(void) { return rosetta_testlaunch_fixture_value() == 42 ? 0 : 1; }