# POSIX Runtime Libraries

Shared runtime for C, Pascal, and assembly programs targeting a POSIX
environment on the Apple IIgs. Written in 65816 assembly and runs on a stock
Apple IIgs; the string/memory core additionally declares an *optional*
coprocessor-offload path (see **Status** below) that is bypassed when no
coprocessor is present.

## Architecture

The design is *one core, three interfaces*: every routine that can be shared
lives in `core/`, and the language directories hold only the startup code and
any thin, language-specific marshaling wrappers.

```
core/           Shared implementation (65816 assembly)
  syscall.s       BRK dispatch wrappers; ABI A=arg0,X=arg1,Y=arg2, carry=error
  memory.s        malloc/free/realloc/calloc via sbrk (first-fit free list)
  string.s        strlen/strcmp/strcpy/strncpy/memcpy/memset/memcmp/strchr/strcat
  stdio.s         Buffered FILE I/O: fputc/fflush/fgetc/_puts_stdout
                    (512-byte stdin/stdout; stderr unbuffered); printf deferred to cciigs C
  fmt.s           Number/string formatting (shared by printf and Pascal Write)
  environ.s       getenv/setenv/unsetenv, environ array
  errno.s         Per-process errno (read-only udata page at $FB04)
  signal.s        signal/sigaction userland wrappers
  setjmp.s        setjmp/longjmp (16-byte jmp_buf)

c/              C-specific code
  crt0_wozix.s    C startup (argc/argv/envp extraction from the exec stack)

pascal/         Pascal-specific code
  prt0_wozix.s    Pascal startup (program-block conventions, Input/Output files)

include/        Headers for C programs
  wozix.h         Master include (syscall numbers, types, constants)
  unistd.h        POSIX declarations
  stdio.h         Standard I/O
  stdlib.h        General utilities
  string.h        String operations
  signal.h        Signal handling
  setjmp.h        Non-local goto
  sys/types.h     Basic system types
  sys/wait.h      Process wait
```

The above is the tree as it exists today. Additional language-specific wrapper
modules (e.g. C `dirent`/`unistd` marshaling, Pascal `WriteLn`/`Concat`/file
wrappers) and the matching `errno.h`/`fcntl.h`/`sys/stat.h`/`termios.h` headers
are planned but not yet present; where the C and Pascal front ends need those
routines today they reach the shared `core/` implementations directly.

## Build (intended workflow)

> The `--target=wozix` code-generation backend and the CMake packaging of these
> modules into linkable `.omf` libraries are **not yet wired into the tree**.
> The commands below illustrate the intended flow, not a proven build.

```bash
# Assemble the runtime modules
asmiigs stdlib/wozix/core/syscall.s -o build/stdlib/wozix_syscall.omf
asmiigs stdlib/wozix/core/memory.s  -o build/stdlib/wozix_memory.omf
# ... etc ...

# Link a C program
cciigs  hello.c -o hello.s --target=wozix
asmiigs hello.s -o hello.omf
linkiigs -o hello wozix_crt0.omf hello.omf wozix_core.omf wozix_c.omf

# Link a Pascal program
pciigs  hello.pas -o hello.s --target=wozix
asmiigs hello.s -o hello.omf
linkiigs -o hello wozix_prt0.omf hello.omf wozix_core.omf wozix_p.omf
```

## Status

Work in progress. The following routines are stubs or simplified placeholders
and are **not yet complete**:

- `memory.s`: `realloc` (copy loop is a placeholder), `calloc` (multiply/zero
  path unfinished)
- `string.s`: `memset` (indexing simplified), `strcat` (register-ordering TODO)
- `environ.s`: `setenv`, `unsetenv` (TODO stubs that return success without
  taking effect)

`core/string.s` also declares an *optional* coprocessor-offload path — it
imports `_gpu_present`, `_gpu_cmd`, `GPU_PARAM`, `GPU_RESP`, and `CMD_MEMOP`,
intended to offload large `memcpy`/`memset`/`strlen`/`strchr` calls. The offload
branch is currently a TODO and always falls through to the pure-65816 software
path, so nothing outside stock hardware is required to run today. Whether that
coprocessor interface belongs in this (public) stdlib is an open scope question.

## Design Principle

One core, three interfaces. Every function that can be shared is in `core/`;
the language-specific directories carry startup and thin parameter marshaling
only. Algorithms that are identical to the main stdlib runtime (`stdlib/runtime/rt.s`)
are modeled on `rt.s` rather than duplicated wholesale.

The runtime targets a stock Apple IIgs. Buffering, first-fit allocation, and the
read-only udata page keep syscall overhead low at 2.8 MHz; the optional
coprocessor-offload branch declared in `core/string.s` is inert unless a
coprocessor is detected (see **Status**).
