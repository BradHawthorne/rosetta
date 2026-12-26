/*
 * unistd.h — POSIX system interface
 */

#ifndef _UNISTD_H
#define _UNISTD_H

#include "wozix.h"

/* Process */
pid_t   fork(void);
int     execve(const char *path, char *const argv[], char *const envp[]);
int     execvp(const char *file, char *const argv[]);
void    _exit(int status);
pid_t   getpid(void);
pid_t   getppid(void);
pid_t   wait(int *status);
pid_t   waitpid(pid_t pid, int *status, int options);
unsigned int sleep(unsigned int seconds);
unsigned int alarm(unsigned int seconds);

/* File I/O */
int     open(const char *path, int flags, ...);
int     close(int fd);
ssize_t read(int fd, void *buf, size_t count);
ssize_t write(int fd, const void *buf, size_t count);
off_t   lseek(int fd, off_t offset, int whence);
int     dup2(int oldfd, int newfd);
int     pipe(int pipefd[2]);
int     unlink(const char *path);
int     link(const char *oldpath, const char *newpath);
int     symlink(const char *target, const char *linkpath);
ssize_t readlink(const char *path, char *buf, size_t bufsiz);
int     rename(const char *oldpath, const char *newpath);

/* Directory */
int     chdir(const char *path);
char   *getcwd(char *buf, size_t size);
int     mkdir(const char *path, mode_t mode);
int     rmdir(const char *path);

/* Credentials */
uid_t   getuid(void);
uid_t   geteuid(void);
gid_t   getgid(void);
gid_t   getegid(void);
int     setuid(uid_t uid);
int     setgid(gid_t gid);

/* Terminal */
int     isatty(int fd);
pid_t   setsid(void);

/* Memory */
void   *sbrk(int increment);
int     brk(void *addr);

/* Misc */
int     ioctl(int fd, unsigned long request, ...);

/* Standard file descriptors */
#define STDIN_FILENO    0
#define STDOUT_FILENO   1
#define STDERR_FILENO   2

#endif /* _UNISTD_H */
