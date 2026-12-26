/*
 * wozix.h — system interface for userland programs
 *
 * Syscall numbers, types, and constants.
 * This is the master include for any C program targeting the runtime.
 *
 * Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
 * Licensed under the MIT License
 */

#ifndef _WOZIX_H
#define _WOZIX_H

/* ── Basic types ──────────────────────────────────────────────────── */
typedef unsigned short  uint16_t;
typedef signed short    int16_t;
typedef unsigned long   uint32_t;
typedef signed long     int32_t;
typedef unsigned char   uint8_t;
typedef signed char     int8_t;
typedef uint16_t        size_t;
typedef int16_t         ssize_t;
typedef int16_t         pid_t;
typedef uint16_t        uid_t;
typedef uint16_t        gid_t;
typedef uint16_t        mode_t;
typedef uint16_t        dev_t;
typedef uint16_t        ino_t;
typedef int16_t         off_t;      /* 16-bit for now; 32-bit via off32_t */
typedef uint32_t        off32_t;    /* large file offsets */
typedef uint32_t        time_t;

/* ── Syscall numbers ──────────────────────────────────────────────── */
/* These MUST match the kernel syscall table exactly */

/* Process management (0-13) */
#define SYS_FORK        0
#define SYS_VFORK       1
#define SYS_EXEC        2
#define SYS_EXIT        3
#define SYS_WAIT        4
#define SYS_WAITPID     5
#define SYS_GETPID      6
#define SYS_GETPPID     7
#define SYS_KILL        8
#define SYS_SIGNAL      9
#define SYS_SIGACTION   10
#define SYS_SIGPROCMASK 11
#define SYS_SIGRETURN   12
#define SYS_ALARM       13

/* Process control (14-21) */
#define SYS_PAUSE       14
#define SYS_SLEEP       15
#define SYS_NICE        16
#define SYS_TIMES       17
#define SYS_GETUID      18
#define SYS_SETUID      19
#define SYS_GETGID      20
#define SYS_SETGID      21

/* Credentials (22-27) */
#define SYS_GETEUID     22
#define SYS_GETEGID     23
#define SYS_SETEUID     24
#define SYS_SETEGID     25
#define SYS_GETGROUPS   26
#define SYS_SETGROUPS   27

/* File operations (28-51) */
#define SYS_OPEN        28
#define SYS_CLOSE       29
#define SYS_READ        30
#define SYS_WRITE       31
#define SYS_LSEEK       32
#define SYS_STAT        33
#define SYS_FSTAT       34
#define SYS_LSTAT       35
#define SYS_DUP         36
#define SYS_DUP2        37
#define SYS_PIPE        38
#define SYS_FCNTL       39
#define SYS_IOCTL       40
#define SYS_MKDIR       41
#define SYS_RMDIR       42
#define SYS_LINK        43
#define SYS_UNLINK      44
#define SYS_RENAME      45
#define SYS_CHDIR       46
#define SYS_FCHDIR      47
#define SYS_GETCWD      48
#define SYS_UMASK       49
#define SYS_CHMOD       50
#define SYS_CHOWN       51

/* File extended (52-60) */
#define SYS_ACCESS      52
#define SYS_TRUNCATE    53
#define SYS_SYMLINK     54
#define SYS_READLINK    55
#define SYS_MKNOD       56
#define SYS_READDIR     57
#define SYS_UTIME       58
#define SYS_FLOCK       59
#define SYS_FSYNC       60

/* Memory (61-62) */
#define SYS_SBRK        61
#define SYS_BRK         62

/* IPC / Semaphores (63-66) */
#define SYS_SEMCREATE   63
#define SYS_SEMWAIT     64
#define SYS_SEMSIGNAL   65
#define SYS_SEMDELETE   66

/* Network / Sockets (67-78) */
#define SYS_SOCKET      67
#define SYS_BIND        68
#define SYS_LISTEN      69
#define SYS_ACCEPT      70
#define SYS_CONNECT     71
#define SYS_SEND        72
#define SYS_RECV        73
#define SYS_SENDTO      74
#define SYS_RECVFROM    75
#define SYS_SELECT      76
#define SYS_SHUTDOWN    77
#define SYS_SETSOCKOPT  78

/* Terminal (79-82) */
#define SYS_TCGETATTR   79
#define SYS_TCSETATTR   80
#define SYS_TCGETPGRP   81
#define SYS_TCSETPGRP   82

/* Session / Job control (83-86) */
#define SYS_SETSID      83
#define SYS_SETPGID     84
#define SYS_GETPGRP     85
#define SYS_GETSID      86

/* Mount / Filesystem (87-92) */
#define SYS_MOUNT       87
#define SYS_UMOUNT      88
#define SYS_SYNC        89
#define SYS_TIME        90
#define SYS_SYSINFO     91
#define SYS_PROCINFO    92

/* Extended (93-99) */
#define SYS_FTRUNCATE   93

/* ── Open flags ───────────────────────────────────────────────────── */
#define O_RDONLY    0x0000
#define O_WRONLY    0x0001
#define O_RDWR      0x0002
#define O_CREAT     0x0040
#define O_TRUNC     0x0200
#define O_APPEND    0x0400
#define O_EXCL      0x0080
#define O_RFORK     0x1000  /* extension: open resource fork */

/* ── File mode bits ───────────────────────────────────────────────── */
#define S_IFMT      0xF000
#define S_IFREG     0x8000
#define S_IFDIR     0x4000
#define S_IFLNK     0xA000
#define S_IFCHR     0x2000
#define S_IFBLK     0x6000
#define S_IFIFO     0x1000
#define S_ISUID     0x0800
#define S_ISGID     0x0400
#define S_ISVTX     0x0200
#define S_IRWXU     0x01C0
#define S_IRUSR     0x0100
#define S_IWUSR     0x0080
#define S_IXUSR     0x0040
#define S_IRWXG     0x0038
#define S_IRWXO     0x0007

/* ── Signal numbers ───────────────────────────────────────────────── */
#define SIGHUP      1
#define SIGINT      2
#define SIGQUIT     3
#define SIGILL      4
#define SIGTRAP     5
#define SIGABRT     6
#define SIGBUS      7
#define SIGFPE      8
#define SIGKILL     9
#define SIGUSR1     10
#define SIGSEGV     11
#define SIGUSR2     12
#define SIGPIPE     13
#define SIGALRM     14
#define SIGTERM     15
#define SIGCHLD     17
#define SIGCONT     18
#define SIGSTOP     19
#define SIGTSTP     20
#define SIGTTIN     21
#define SIGTTOU     22

#define SIG_DFL     ((void (*)(int))0)
#define SIG_IGN     ((void (*)(int))1)

/* ── Wait flags ───────────────────────────────────────────────────── */
#define WNOHANG     1
#define WUNTRACED   2

/* ── Errno values ─────────────────────────────────────────────────── */
#define EPERM       1
#define ENOENT      2
#define ESRCH       3
#define EINTR       4
#define EIO         5
#define ENXIO       6
#define E2BIG       7
#define ENOEXEC     8
#define EBADF       9
#define ECHILD      10
#define EAGAIN      11
#define ENOMEM      12
#define EACCES      13
#define EFAULT      14
#define EBUSY       16
#define EEXIST      17
#define ENODEV      19
#define ENOTDIR     20
#define EISDIR      21
#define EINVAL      22
#define EMFILE      24
#define ENFILE      23
#define ENOTTY      25
#define EFBIG       27
#define ENOSPC      28
#define ESPIPE      29
#define EROFS       30
#define EPIPE       32
#define ENAMETOOLONG 36
#define ENOSYS      38
#define ENOTEMPTY   39
#define ELOOP       40
#define ENOTSUP     95

#endif /* _WOZIX_H */
