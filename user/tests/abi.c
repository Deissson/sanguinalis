/* Checks of the native ABI contract, run in the booted system. */
#include <sanguinalis.h>

int main(int, char **);
static int n, fails;
#define T(what, cond) do { n++; if (!(cond)) { fails++; printf("not ok - %s (errno %d)\n", what, errno); } } while (0)
#define E(what, call, err) do { errno = 0; long r_ = (long)(call); n++; \
	if (r_ != -1 || errno != (err)) { fails++; printf("not ok - %s: %ld errno %d\n", what, r_, errno); } } while (0)

static int child(void (*f)(void))
{
	int st = -1;
	pid_t p = fork();
	if (!p) {
		f();
		_exit(0);
	}
	return waitpid(p, &st, 0) == p ? st : -1;
}
static void wild(void) { *(volatile int *)16 = 1; }
static void textwrite(void) { *(volatile char *)(uintptr_t)main = 1; }
static void stackexec(void) { char c[1] = { (char)0xc3 }; ((void (*)(void))(uintptr_t)c)(); }
static void kernelread(void) { *(volatile long *)0xffffffffc0100000; }
static void privileged(void) { __asm__ volatile("cli"); }
static double fp(double x) { return x * 1.5; }

int main(int argc, char **argv)
{
	char b[128];
	int p[2], st, fd;
	struct stat s;
	T("argv", argc >= 1 && argv[argc] == 0);
	T("clock advances", nanotime() < nanotime() + 1);
	/* files */
	T("create", (fd = open("/tmp/a", O_RDWR | O_CREAT | O_TRUNC)) >= 0);
	T("write", write(fd, "hello", 5) == 5);
	T("sparse seek", lseek(fd, 10000, SEEK_SET) == 10000 && write(fd, "x", 1) == 1);
	T("fstat", fstat(fd, &s) == 0 && s.size == 10001 && s.mode >> 12 == S_IFREG);
	T("hole reads zero", lseek(fd, 5, SEEK_SET) == 5 && read(fd, b, 4) == 4 && !b[0] && !b[3]);
	T("close", close(fd) == 0);
	E("double close", close(fd), EBADF);
	E("exclusive create", open("/tmp/a", O_CREAT | O_EXCL | O_RDWR), EEXIST);
	E("missing", open("/nope", O_RDONLY), ENOENT);
	E("file as directory", open("/tmp/a/b", O_RDONLY), ENOTDIR);
	E("write a directory", open("/tmp", O_RDWR), EISDIR);
	E("bad pointer", read(open("/dev/zero", O_RDONLY), (void *)16, 4), EFAULT);
	E("kernel pointer", write(1, (void *)0xffffffffc0100000, 4), EFAULT);
	E("unknown call", __syscall(4095, 0, 0, 0, 0, 0, 0) == -ENOSYS ? (errno = ENOSYS, -1) : 0, ENOSYS);
	/* memory */
	char *m = mmap(0, 3 * 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
	T("map", m != MAP_FAILED && !m[0] && !m[12287]);
	m[4096] = 7;
	T("protect", mprotect(m, 4096, PROT_READ) == 0 && m[4096] == 7);
	T("unmap", munmap(m, 3 * 4096) == 0);
	E("w+x", mmap(0, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0), EACCES);
	char *h = malloc(100), *big = malloc(300000);
	T("malloc", h && big && (memset(h, 1, 100), memset(big, 2, 300000), h[99] == 1));
	h = realloc(h, 5000);
	T("realloc", h && h[99] == 1);
	free(h);
	free(big);
	/* faults kill only the child, with the right signal */
	T("wild write", child(wild) == 11);
	T("text is read-only", child(textwrite) == 11);
	T("stack is not executable", child(stackexec) == 11);
	T("kernel is unreadable", child(kernelread) == 11);
	T("privileged instruction", child(privileged) == 10);
	/* pipes and processes */
	T("pipe", pipe(p) == 0);
	double d = fp(3);
	pid_t c = fork();
	if (!c) {
		d = fp(100);
		close(p[0]);
		for (int i = 0; i < 100; i++)
			write(p[1], b, 100);
		_exit(d == 150 ? 42 : 1);
	}
	close(p[1]);
	int got = 0;
	for (ssize_t r; (r = read(p[0], b, sizeof b)) > 0;)
		got += r;
	T("pipe carries everything", got == 10000);
	T("wait", waitpid(c, &st, 0) == c && WEXITSTATUS(st) == 42 && !WTERMSIG(st));
	T("fp state survives a switch", d == 4.5);
	E("no children", waitpid(-1, 0, 0), ECHILD);
	close(p[0]);
	pipe(p);
	close(p[0]);
	E("pipe with no reader", write(p[1], b, 1), EPIPE);
	close(p[1]);
	E("kill nobody", kill(9999, 0), ESRCH);
	E("exec missing", execve("/nope", argv, environ), ENOENT);
	E("exec a text file", execve("/etc/motd", argv, environ), ENOEXEC);
	/* copy-on-write: four writers at once, each through its own pipe message */
	static int page[8][1024];
	pipe(p);
	for (int k = 1; k <= 4; k++)
		if (!fork()) {
			int ok = 1;
			for (int r = 0; r < 200; r++)
				for (int i = 0; i < 8; i++) {
					page[i][k] += k;
					ok &= page[i][k] == (r + 1) * k && !page[i][k % 4 + 1];
				}
			write(p[1], &ok, 4);
			_exit(0);
		}
	int all = 1, one;
	for (int k = 0; k < 4; k++) {
		all &= read(p[0], &one, 4) == 4 && one;
		waitpid(-1, 0, 0);
	}
	T("copy-on-write", all && !page[0][1] && !page[7][4]);
	/* waiting */
	struct pollfd pf = { p[0], POLLIN, 0 };
	uint64_t t0 = nanotime();
	T("poll times out", poll(&pf, 1, 30) == 0 && nanotime() - t0 >= 30000000);
	write(p[1], "x", 1);
	T("poll sees data", poll(&pf, 1, -1) == 1 && pf.revents == POLLIN);
	t0 = nanotime();
	T("sleep", nanosleep_ns(20000000) == 0 && nanotime() - t0 >= 20000000);
	/* a pseudo-terminal runs a program that ^C stops */
	int m0 = open("/dev/ptmx", O_RDWR), num;
	T("ptmx", m0 >= 0 && ioctl(m0, TIOCGPTN, &num) == 0);
	if (!(c = fork())) {
		snprintf(b, sizeof b, "/dev/pts/%d", num);
		setpgid(0, 0);
		int sl = open(b, O_RDWR);
		ioctl(sl, TIOCSCTTY, 0);
		dup2(sl, 0);
		write(sl, "up\n", 3);
		read(0, b, sizeof b);
		write(sl, b, 3);
		for (;;)
			read(0, b, sizeof b);
	}
	memset(b, 0, sizeof b);
	T("pty output", read(m0, b, sizeof b) == 4 && !strcmp(b, "up\r\n"));
	write(m0, "abc\n", 4);
	for (got = 0; got < 8;) {
		ssize_t r = read(m0, b + got, sizeof b - got);
		if (r <= 0)
			break;
		got += r;
	}
	T("pty echo and line", !memcmp(b, "abc\r\nabc", 8));
	write(m0, "\3", 1);
	T("^C", waitpid(c, &st, 0) == c && WTERMSIG(st) == 2);
	close(m0);
	snprintf(b, sizeof b, "%5d|%-4s|%04x|%lu|%.2s|%c%%", -42, "ab", 255, 1ul << 40, "xyz", 'q');
	T("snprintf", !strcmp(b, "  -42|ab  |00ff|1099511627776|xy|q%"));
	printf("native abi: %d checks, %d failed\n", n, fails);
	return fails != 0;
}
