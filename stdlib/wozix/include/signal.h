/*
 * signal.h — Signal handling
 */

#ifndef _SIGNAL_H
#define _SIGNAL_H

#include "wozix.h"

typedef void (*sighandler_t)(int);

sighandler_t signal(int signum, sighandler_t handler);
int     kill(pid_t pid, int sig);
int     raise(int sig);

/* sigaction (POSIX) */
struct sigaction {
    sighandler_t sa_handler;
    uint32_t     sa_mask;       /* 32-bit signal mask */
    int          sa_flags;
};

int     sigaction(int signum, const struct sigaction *act, struct sigaction *oldact);
int     sigprocmask(int how, const uint32_t *set, uint32_t *oldset);
int     sigsuspend(const uint32_t *mask);

#define SIG_BLOCK       0
#define SIG_UNBLOCK     1
#define SIG_SETMASK     2

#endif /* _SIGNAL_H */
