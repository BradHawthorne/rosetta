/* signal.h - Signal handling for Apple IIgs / cciigs */
#ifndef _SIGNAL_H
#define _SIGNAL_H

typedef int sig_atomic_t;
typedef void (*sig_handler_t)(int);

#define SIG_DFL ((sig_handler_t)0)
#define SIG_IGN ((sig_handler_t)1)
#define SIG_ERR ((sig_handler_t)-1)

/* C89 required signals */
#define SIGABRT 1
#define SIGFPE  2
#define SIGILL  3
#define SIGINT  4
#define SIGSEGV 5
#define SIGTERM 6

sig_handler_t signal(int sig, sig_handler_t handler);
int raise(int sig);

#endif /* _SIGNAL_H */
