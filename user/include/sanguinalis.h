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
enum { EPERM = 1, ENOENT, ESRCH, EINTR, EIO, ENXIO, ENOEXEC = 8, EBADF, ECHILD, ENOMEM = 12, EACCES, EFAULT, EBUSY = 16, EEXIST, ENODEV = 19,
	ENOTDIR = 20, EISDIR, EINVAL, EMFILE = 24, ENOTTY, EFBIG = 27, ENOSPC, ESPIPE, EROFS, EPIPE = 32, ERANGE = 34, EAGAIN, ENOTSUP = 45,
	ETIMEDOUT = 60, ECONNREFUSED, ENAMETOOLONG = 63, EHOSTUNREACH = 65, ENOTEMPTY = 66, ENOSYS = 78 };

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
struct sysinfo { uint64_t ram, used, uptime, procs, idle; }; /* bytes, bytes, ns, count, ns */
int sysinfo(struct sysinfo *);
int kill(pid_t, int);
_Noreturn void _exit(int);
_Noreturn void exit(int);
uint64_t nanotime(void); /* since boot */
long unixtime(void); /* seconds since 1970, or since boot when nobody knows the date */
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
enum { EV_KEY = 1, EV_BUTTON, EV_REL, EV_ABS, EV_WHEEL, EV_SCREEN }; /* key code: USB HID usage; x: 1 down, 0 up; EV_ABS: 0..32767;
 * EV_SCREEN: x 0 a program took the screen through /dev/dri, 1 it is back and must be repainted */
struct input_event { uint8_t type, code; int16_t x, y; uint16_t ms; };

/* screen: map the pixels of /dev/fb0 with MAP_SHARED; 0x00rrggbb each. The text console returns on close */
struct fbinfo { uint32_t w, h, pitch, bpp; };
#define FBGET 0x40104601ul

/* audio: open /dev/audio0 to play (write) or record the mix (read), always 48 kHz stereo int16_t */
struct audioctl { uint32_t rate, channels, bits, kind, volume, master, mute, to, waiting, delay, late, node; };
#define AUDIOGET 0x40304101ul /* kind: 0 no sound card (silence), 1 Intel HDA; late: times the card ran dry */
#define AUDIOSET 0x80304102ul /* sets volume and master (0..256), mute, and to: bit 0 the card, bit n + 1 node n */

/* network: IPv4 only. The BSD calls and constants, with addresses passed as void * */
typedef uint32_t socklen_t;
struct in_addr { uint32_t s_addr; };
struct sockaddr_in { uint8_t sin_len, sin_family; uint16_t sin_port; struct in_addr sin_addr; uint8_t sin_zero[8]; };
enum { AF_INET = 2, SOCK_STREAM = 1, SOCK_DGRAM, SOCK_CLOEXEC = 0x10000000, SOCK_NONBLOCK = 0x20000000 };
enum { IPPROTO_ICMP = 1, IPPROTO_TCP = 6, IPPROTO_UDP = 17, SOL_SOCKET = 0xffff, SO_REUSEADDR = 4, SO_ERROR = 0x1007 };
enum { SHUT_RD, SHUT_WR, SHUT_RDWR, MSG_DONTWAIT = 0x80 };
#define htons(v) __builtin_bswap16(v)
#define ntohs(v) __builtin_bswap16(v)
#define htonl(v) __builtin_bswap32(v)
#define ntohl(v) __builtin_bswap32(v)
int socket(int, int, int); /* SOCK_DGRAM with IPPROTO_ICMP: echo requests and replies */
int bind(int, const void *, socklen_t);
int listen(int, int);
int accept(int, void *, socklen_t *);
int connect(int, const void *, socklen_t);
int shutdown(int, int);
ssize_t send(int, const void *, size_t, int);
ssize_t recv(int, void *, size_t, int);
ssize_t sendto(int, const void *, size_t, int, const void *, socklen_t);
ssize_t recvfrom(int, void *, size_t, int, void *, socklen_t *);
int setsockopt(int, int, int, const void *, socklen_t);
int getsockopt(int, int, int, void *, socklen_t *);
struct netif { uint8_t mac[6], kind, link; uint32_t ip, mask, gw, dns; }; /* host order; kind 0: no interface */
#define NETGET 0x40184e01ul /* ioctl on any socket */
#define NETSET 0x80184e02ul
struct sockaddr_in ipv4(uint32_t ip, int port); /* the helpers below use host order */
int inet_ip(const char *, uint32_t *);
char *ip_str(uint32_t, char[16]);
int resolve(const char *, uint32_t *);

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
