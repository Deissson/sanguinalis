/* The whole native C interface. The usual names (<stdio.h>, <unistd.h>, ...) include this file.
 * Flag, errno and signal numbers are the BSD ones; structures are native. */
#ifndef _SANGUINALIS_H
#define _SANGUINALIS_H
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <sanguinalis/syscall.h>

typedef long ssize_t, off_t;
typedef int pid_t;

extern int errno;
extern char **environ;
enum { EPERM = 1, ENOENT, ESRCH, EINTR, EIO, ENOEXEC = 8, EBADF, ECHILD, ENOMEM = 12, EACCES, EFAULT, EEXIST = 17,
	ENOTDIR = 20, EISDIR, EINVAL, EMFILE = 24, ENOTTY, EFBIG = 27, ENOSPC, ESPIPE, EROFS, EPIPE = 32, ERANGE = 34, EAGAIN,
	ETIMEDOUT = 60, ECONNREFUSED, ENAMETOOLONG = 63, ENOTEMPTY = 66, ENOSYS = 78 };

/* files */
enum { O_RDONLY, O_WRONLY, O_RDWR, O_NONBLOCK = 4, O_APPEND = 8, O_CREAT = 0x200, O_TRUNC = 0x400, O_EXCL = 0x800,
	O_DIRECTORY = 0x20000, O_CLOEXEC = 0x100000 };
enum { SEEK_SET, SEEK_CUR, SEEK_END };
enum { S_IFIFO = 1, S_IFCHR, S_IFDIR = 4, S_IFREG = 8, S_IFSOCK = 12 }; /* mode >> 12, and dirent.kind */
struct stat { uint64_t size, ino, mtime; uint32_t mode, nlink; };
struct dirent { uint32_t ino; uint8_t kind, len; char name[58]; };
int open(const char *, int, ...);
int close(int);
ssize_t read(int, void *, size_t);
ssize_t write(int, const void *, size_t);
off_t lseek(int, off_t, int);
int stat(const char *, struct stat *);
int fstat(int, struct stat *);
ssize_t readdir(int, struct dirent *, size_t bytes); /* bytes filled, 0 at the end */
int pipe(int[2]);
int dup2(int, int);
int chdir(const char *);
char *getcwd(char *, size_t);
int mkdir(const char *);
int unlink(const char *);
int rename(const char *, const char *);
int sync(void);

/* processes */
pid_t fork(void);
int execve(const char *, char *const[], char *const[]);
int execvp(const char *, char *const[]);
pid_t waitpid(pid_t, int *, int);
enum { WNOHANG = 1 };
#define WEXITSTATUS(s) ((s) >> 8 & 255)
#define WTERMSIG(s) ((s) & 127)
pid_t getpid(void);
int setpgid(pid_t, pid_t);
struct sysinfo { uint64_t ram, used, uptime, procs; }; /* bytes, bytes, ns, count */
int sysinfo(struct sysinfo *);
int kill(pid_t, int);
_Noreturn void _exit(int);
_Noreturn void exit(int);
uint64_t nanotime(void); /* since boot */
int nanosleep_ns(uint64_t);
enum { POLLIN = 1, POLLOUT = 4, POLLHUP = 16 };
struct pollfd { int fd; short events, revents; };
int poll(struct pollfd *, unsigned, int ms);
int ioctl(int, unsigned long, ...);
/* terminals: struct termios is iflag, oflag, cflag, lflag, cc[20], ispeed, ospeed */
struct termios { uint32_t iflag, oflag, cflag, lflag; uint8_t cc[20]; uint32_t ispeed, ospeed; };
struct winsize { uint16_t row, col, xpixel, ypixel; };
enum { ECHO = 8, ISIG = 0x80, ICANON = 0x100 };
#define TIOCGETA 0x402c7413ul
#define TIOCSETA 0x802c7414ul
#define TIOCGWINSZ 0x40087468ul
#define TIOCSWINSZ 0x80087467ul
#define TIOCGPGRP 0x40047477ul
#define TIOCSPGRP 0x80047476ul
#define TIOCSCTTY 0x20007461ul
#define TIOCGPTN 0x4004740ful
#define FIONREAD 0x4004667ful
#define FIONBIO 0x8004667eul
enum { RB_AUTOBOOT, RB_POWEROFF };
int reboot(int);

/* input: read whole events from /dev/input0 */
enum { EV_KEY = 1, EV_BUTTON, EV_REL, EV_ABS, EV_WHEEL }; /* key code: USB HID usage; x: 1 down, 0 up; EV_ABS: 0..32767 */
struct input_event { uint8_t type, code; int16_t x, y; uint16_t ms; };

/* memory */
enum { PROT_NONE, PROT_READ, PROT_WRITE, PROT_EXEC = 4 };
enum { MAP_SHARED = 1, MAP_PRIVATE, MAP_FIXED = 0x10, MAP_ANON = 0x1000 };
#define MAP_FAILED ((void *)-1)
void *mmap(void *, size_t, int, int, int, off_t);
int munmap(void *, size_t);
int mprotect(void *, size_t, int);
void *malloc(size_t);
void *calloc(size_t, size_t);
void *realloc(void *, size_t);
void free(void *);

/* strings */
void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
int memcmp(const void *, const void *, size_t);
size_t strlen(const char *);
int strcmp(const char *, const char *);
int strncmp(const char *, const char *, size_t);
char *strchr(const char *, int);
char *strrchr(const char *, int);
long strtol(const char *, char **, int);
int atoi(const char *);
const char *strerror(int);

/* output: %d %u %x %s %c %% with -, 0, width, .precision (strings) and l/z */
int dprintf(int, const char *, ...) __attribute__((format(printf, 2, 3)));
int printf(const char *, ...) __attribute__((format(printf, 1, 2)));
int snprintf(char *, size_t, const char *, ...) __attribute__((format(printf, 3, 4)));
int vsnprintf(char *, size_t, const char *, va_list);
#endif
