/* rosetta_testlaunch -- run one CTest command with Windows error dialogs off.
 *
 * Ledger TST-24.  A plain `ctest` runs in CMake's "interactive debug mode":
 * it starts every test with CREATE_DEFAULT_ERROR_MODE (CMake's libuv,
 * src/win/process.c; cmProcess.cxx asks for the parent's mode only when
 * --interactive-debug-mode 0 or a dashboard model is in effect).  A test
 * process therefore has error mode 0, and any process it starts inherits 0: a
 * DLL the loader cannot find, or a crash, raises a modal box on the desktop
 * and the test waits for a click.  On 17 Nov 2026 a deasmiigs linked against
 * MSYS2's libcurl, run with ucrt64\bin off PATH, raised 200 such boxes.
 *
 * This launcher sets the no-dialog error mode and starts the rest of its own
 * command line unchanged.  A child inherits the error mode of its parent
 * (SetErrorMode documentation) unless it is created with
 * CREATE_DEFAULT_ERROR_MODE, which Python's subprocess and Rosetta's tools do
 * not use, so the whole test process tree gets it: a load failure becomes exit
 * code 0xC0000135 and a crash its exception code, and the test simply fails.
 *
 * Nothing else changes.  The standard handles, the environment and the
 * working directory are inherited, and the exit code is passed back.  The
 * direct child goes into a kill-on-close job (silent breakaway for anything
 * it starts), so a CTest timeout that terminates this launcher still ends the
 * test process itself, as it did before the launcher existed.
 *
 * Usage (CMake inserts it; see ROSETTA_TEST_WRAP in the top CMakeLists.txt):
 *     rosetta_testlaunch <program> [args...]
 */
#if !defined(_WIN32)
#error "rosetta_testlaunch is Windows-only"
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* The command line after argv[0], with its quoting intact (argv[0] follows the
 * CommandLineToArgvW rule: up to the closing quote if it opens with one, else
 * up to the first space or tab). */
static wchar_t *after_argv0(wchar_t *p)
{
    if (*p == L'"') {
        for (++p; *p && *p != L'"'; ++p) {}
        if (*p == L'"') ++p;
    } else {
        while (*p && *p != L' ' && *p != L'\t') ++p;
    }
    while (*p == L' ' || *p == L'\t') ++p;
    return p;
}

static void say(const char *msg)
{
    DWORD n;
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    if (err && err != INVALID_HANDLE_VALUE)
        WriteFile(err, msg, (DWORD)lstrlenA(msg), &n, NULL);
}

int main(void)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX |
                 SEM_NOOPENFILEERRORBOX);

    wchar_t *cmd = after_argv0(GetCommandLineW());
    if (!*cmd) {
        say("usage: rosetta_testlaunch <program> [args...]\n");
        return 2;
    }

    HANDLE job = CreateJobObjectW(NULL, NULL);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
        ZeroMemory(&li, sizeof li);
        li.BasicLimitInformation.LimitFlags =
            JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
        if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li)) {
            CloseHandle(job);
            job = NULL;
        }
    }

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_SUSPENDED, NULL, NULL, &si, &pi)) {
        say("rosetta_testlaunch: cannot start the test command\n");
        return 127;
    }
    /* Without a job (or if a surrounding job forbids it) the test still runs;
     * only the timeout clean-up is lost. */
    if (job && !AssignProcessToJobObject(job, pi.hProcess)) {
        CloseHandle(job);
        job = NULL;
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    if (job) CloseHandle(job);
    return (int)code;
}