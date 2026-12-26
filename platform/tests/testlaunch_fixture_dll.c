/* Ledger TST-24 fixture: a DLL that platform_test_launcher deliberately keeps
 * out of reach, so its importer fails to load (0xC0000135). */
__declspec(dllexport) int rosetta_testlaunch_fixture_value(void) { return 42; }