/*
 * sys/wait.h — Process wait
 */

#ifndef _SYS_WAIT_H
#define _SYS_WAIT_H

#include "../wozix.h"

/* Wait status macros */
#define WIFEXITED(s)    (((s) & 0xFF) == 0)
#define WEXITSTATUS(s)  (((s) >> 8) & 0xFF)
#define WIFSIGNALED(s)  (((s) & 0x7F) > 0 && ((s) & 0x7F) < 0x7F)
#define WTERMSIG(s)     ((s) & 0x7F)
#define WIFSTOPPED(s)   (((s) & 0xFF) == 0x7F)
#define WSTOPSIG(s)     (((s) >> 8) & 0xFF)

#endif /* _SYS_WAIT_H */
