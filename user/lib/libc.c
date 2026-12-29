/* The rest of the native libc: system-call wrappers, malloc and formatted output. */
#include <sanguinalis.h>

static long ret(long r)
{
	if (r < 0 && r > -4096) {
		errno = -r;
		return -1;
	}
	return r;
}
#define S(n, a, b, c, d, e, f) ret(__syscall(SYS_##n, (long)(a), (long)(b), (long)(c), (long)(d), (long)(e), (long)(f)))

int open(const char *p, int fl, ...) { return S(open, p, fl, 0, 0, 0, 0); }
int close(int fd) { return S(close, fd, 0, 0, 0, 0, 0); }
ssize_t read(int fd, void *b, size_t n) { return S(read, fd, b, n, 0, 0, 0); }
ssize_t write(int fd, const void *b, size_t n) { return S(write, fd, b, n, 0, 0, 0); }
off_t lseek(int fd, off_t o, int w) { return S(seek, fd, o, w, 0, 0, 0); }
int stat(const char *p, struct stat *st)
{
	if (!p) {
		errno = EFAULT;
		return -1;
	}
	return S(stat, p, st, 0, 0, 0, 0);
}
int fstat(int fd, struct stat *st) { return S(stat, 0, st, fd, 0, 0, 0); }
ssize_t readdir(int fd, struct dirent *d, size_t n) { return S(readdir, fd, d, n, 0, 0, 0); }
int pipe(int p[2]) { return S(pipe, p, 0, 0, 0, 0, 0); }
int dup2(int a, int b) { return S(dup2, a, b, 0, 0, 0, 0); }
int chdir(const char *p) { return S(chdir, p, 0, 0, 0, 0, 0); }
char *getcwd(char *b, size_t n) { return S(getcwd, b, n, 0, 0, 0, 0) < 0 ? 0 : b; }
int mkdir(const char *p) { return S(mkdir, p, 0, 0, 0, 0, 0); }
int unlink(const char *p) { return S(unlink, p, 0, 0, 0, 0, 0); }
int rename(const char *a, const char *b) { return S(rename, a, b, 0, 0, 0, 0); }
int sync(void) { return S(sync, 0, 0, 0, 0, 0, 0); }
pid_t fork(void) { return S(fork, 0, 0, 0, 0, 0, 0); }
int execve(const char *p, char *const a[], char *const e[]) { return S(exec, p, a, e, 0, 0, 0); }
pid_t waitpid(pid_t p, int *st, int fl) { return S(wait, p, st, fl, 0, 0, 0); }
pid_t getpid(void) { return S(getpid, 0, 0, 0, 0, 0, 0); }
int kill(pid_t p, int s) { return S(kill, p, s, 0, 0, 0, 0); }
uint64_t nanotime(void) { return S(clock, 0, 0, 0, 0, 0, 0); }
long unixtime(void) { return S(clock, 1, 0, 0, 0, 0, 0) / 1000000000; }
int nanosleep_ns(uint64_t ns) { return S(sleep, ns, 0, 0, 0, 0, 0); }
int setpgid(pid_t p, pid_t g) { return S(setpgid, p, g, 0, 0, 0, 0); }
int sysinfo(struct sysinfo *i) { return S(info, i, 0, 0, 0, 0, 0); }
int poll(struct pollfd *p, unsigned n, int ms) { return S(poll, p, n, ms, 0, 0, 0); }
int reboot(int how) { return S(power, how, 0, 0, 0, 0, 0); }
void *mmap(void *a, size_t n, int pr, int fl, int fd, off_t o) { return (void *)S(map, a, n, pr, fl, fd, o); }
int munmap(void *a, size_t n) { return S(unmap, a, n, 0, 0, 0, 0); }
int mprotect(void *a, size_t n, int pr) { return S(protect, a, n, pr, 0, 0, 0); }
int ioctl(int fd, unsigned long op, ...)
{
	va_list ap;
	va_start(ap, op);
	long arg = va_arg(ap, long);
	va_end(ap);
	return S(ctl, fd, op, arg, 0, 0, 0);
}
void _exit(int st)
{
	for (;;)
		S(exit, st, 0, 0, 0, 0, 0);
}
void exit(int st) { _exit(st); } /* output is unbuffered: nothing to flush */

int execvp(const char *p, char *const argv[])
{
	char b[128];
	if (strchr(p, '/'))
		return execve(p, argv, environ);
	snprintf(b, sizeof b, "/bin/%s", p); /* the only place programs live */
	return execve(b, argv, environ);
}

/* malloc: power-of-two size classes over 64 KiB arenas; big blocks go straight to mmap. */
struct hdr { size_t size; struct hdr *next; };
static struct hdr *bins[17];
static char *arena, *arena_end;

void *malloc(size_t n)
{
	int c = 5;
	if (n > PTRDIFF_MAX - 8192)
		return 0;
	n += sizeof(struct hdr);
	if (n > 1 << 16) {
		n = (n + 4095) & ~4095ul;
		struct hdr *h = mmap(0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
		if (h == MAP_FAILED)
			return 0;
		h->size = n;
		return h + 1;
	}
	while (1ul << c < n)
		c++;
	struct hdr *h = bins[c];
	if (h) {
		bins[c] = h->next;
		return h + 1;
	}
	if ((size_t)(arena_end - arena) < 1ul << c) {
		char *m = mmap(0, 1 << 18, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
		if (m == MAP_FAILED)
			return 0;
		arena = m;
		arena_end = m + (1 << 18);
	}
	h = (struct hdr *)arena;
	arena += 1ul << c;
	h->size = 1ul << c;
	return h + 1;
}
void free(void *p)
{
	struct hdr *h = (struct hdr *)p - 1;
	if (!p)
		return;
	if (h->size > 1 << 16) {
		munmap(h, h->size);
		return;
	}
	int c = __builtin_ctzl(h->size);
	h->next = bins[c];
	bins[c] = h;
}
void *calloc(size_t a, size_t b)
{
	size_t n;
	void *p = __builtin_mul_overflow(a, b, &n) ? 0 : malloc(n);
	return p ? memset(p, 0, n) : 0;
}
void *realloc(void *p, size_t n)
{
	size_t old = p ? ((struct hdr *)p - 1)->size - sizeof(struct hdr) : 0;
	if (p && n <= old)
		return p;
	void *q = malloc(n);
	if (q && p) {
		memcpy(q, p, old);
		free(p);
	}
	return q;
}

long strtol(const char *s, char **end, int base)
{
	long v = 0;
	int neg = 0, d;
	while (*s == ' ' || *s == '\t')
		s++;
	if (*s == '-' || *s == '+')
		neg = *s++ == '-';
	if ((!base || base == 16) && s[0] == '0' && (s[1] | 32) == 'x') {
		s += 2;
		base = 16;
	}
	if (!base)
		base = 10;
	for (;; s++) {
		d = *s >= '0' && *s <= '9' ? *s - '0' : (*s | 32) >= 'a' && (*s | 32) <= 'z' ? (*s | 32) - 'a' + 10 : 99;
		if (d >= base)
			break;
		v = v * base + d;
	}
	if (end)
		*end = (char *)s;
	return neg ? -v : v;
}
int atoi(const char *s) { return strtol(s, 0, 10); }

const char *strerror(int e)
{
	static const struct { char e; const char *s; } t[] = { { ENOENT, "not found" }, { ESRCH, "no such process" }, { EIO, "I/O error" },
		{ ENOEXEC, "wrong file format" }, { EBUSY, "busy" }, { ENODEV, "no such device" }, { ENOTSUP, "not supported" }, { ENOMEM, "out of memory" }, { EACCES, "permission denied" }, { EEXIST, "exists" },
		{ ENOTDIR, "not a directory" }, { EISDIR, "is a directory" }, { EINVAL, "invalid argument" }, { ENOSPC, "no space" },
		{ EROFS, "read-only file system" }, { ETIMEDOUT, "timed out" }, { ECONNREFUSED, "connection refused" },
		{ EHOSTUNREACH, "no route or name" }, { ENXIO, "no such device" }, { ENOTEMPTY, "directory not empty" }, { ENOSYS, "not supported" } };
	static char b[16];
	for (unsigned i = 0; i < sizeof t / sizeof *t; i++)
		if (t[i].e == e)
			return t[i].s;
	snprintf(b, sizeof b, "error %d", e);
	return b;
}

int vsnprintf(char *out, size_t cap, const char *f, va_list ap)
{
	size_t n = 0;
#define PUT(c) do { if (n + 1 < cap) out[n] = (c); n++; } while (0)
	for (; *f; f++) {
		if (*f != '%') {
			PUT(*f);
			continue;
		}
		int left = 0, zero = 0, width = 0, prec = -1, lng = 0, neg = 0;
		char tmp[24], *s = tmp + sizeof tmp;
		for (f++; *f == '-' || *f == '0'; f++)
			*f == '-' ? (left = 1) : (zero = 1);
		if (*f == '*') {
			width = va_arg(ap, int);
			f++;
		} else
			while (*f >= '0' && *f <= '9')
				width = width * 10 + *f++ - '0';
		if (*f == '.') {
			if (*++f == '*') {
				prec = va_arg(ap, int);
				f++;
			} else
				for (prec = 0; *f >= '0' && *f <= '9'; f++)
					prec = prec * 10 + *f - '0';
		}
		for (; *f == 'l' || *f == 'z'; f++)
			lng = 1;
		size_t len;
		if (*f == 's') {
			s = va_arg(ap, char *);
			if (!s)
				s = "(null)";
			for (len = 0; (prec < 0 || len < (size_t)prec) && s[len]; len++)
				;
		} else if (*f == 'd' || *f == 'u' || *f == 'x') {
			unsigned long v = lng ? va_arg(ap, unsigned long) : *f == 'd' ? (unsigned long)(long)va_arg(ap, int) : va_arg(ap, unsigned);
			if (*f == 'd' && (long)v < 0) {
				neg = 1;
				v = -v;
			}
			unsigned b = *f == 'x' ? 16 : 10;
			do
				*--s = "0123456789abcdef"[v % b];
			while (v /= b);
			if (neg && !zero)
				*--s = '-';
			len = tmp + sizeof tmp - s;
		} else {
			*--s = *f == 'c' ? va_arg(ap, int) : *f;
			len = 1;
		}
		int pad = width - (int)len - (neg && zero);
		if (neg && zero)
			PUT('-');
		for (; !left && pad > 0; pad--)
			PUT(zero ? '0' : ' ');
		for (size_t i = 0; i < len; i++)
			PUT(s[i]);
		for (; pad > 0; pad--)
			PUT(' ');
	}
	if (cap)
		out[n < cap ? n : cap - 1] = 0;
	return n;
}
int snprintf(char *b, size_t n, const char *f, ...)
{
	va_list ap;
	va_start(ap, f);
	int r = vsnprintf(b, n, f, ap);
	va_end(ap);
	return r;
}
static int vdprintf_(int fd, const char *f, va_list ap)
{
	char b[1024];
	int n = vsnprintf(b, sizeof b, f, ap); /* longer output is cut at 1023 bytes */
	return write(fd, b, n < (int)sizeof b ? n : (int)sizeof b - 1);
}
int dprintf(int fd, const char *f, ...)
{
	va_list ap;
	va_start(ap, f);
	int r = vdprintf_(fd, f, ap);
	va_end(ap);
	return r;
}
int printf(const char *f, ...)
{
	va_list ap;
	va_start(ap, f);
	int r = vdprintf_(1, f, ap);
	va_end(ap);
	return r;
}
