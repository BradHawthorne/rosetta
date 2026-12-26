/* errno.h - Error codes for Apple IIgs / cciigs */
#ifndef _ERRNO_H
#define _ERRNO_H

extern int errno;

/* C89 required */
#define EDOM    1   /* Math argument out of domain */
#define ERANGE  2   /* Result too large */

/* Common POSIX-compatible codes for GS/OS */
#define EINVAL  3   /* Invalid argument */
#define ENOMEM  4   /* Out of memory */
#define EIO     5   /* I/O error */
#define EACCES  6   /* Permission denied */
#define ENOENT  7   /* No such file or directory */
#define EEXIST  8   /* File exists */
#define EMFILE  9   /* Too many open files */
#define ENOSPC 10   /* No space left on device */
#define EBADF  11   /* Bad file descriptor */

#endif /* _ERRNO_H */
