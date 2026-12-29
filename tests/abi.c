/* FreeBSD/amd64 ABI edge checks, built as an ordinary static FreeBSD program (scripts/fixtures.sh). */
#include <sys/param.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/ucontext.h>
#include <sys/uio.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void);
static int fails, n;
#define T(what, cond) do { n++; if (!(cond)) { fails++; printf("not ok - %s (errno %d)\n", what, errno); } } while (0)
#define E(what, call, err) do { errno = 0; long r_ = (long)(call); n++; \
	if (r_ != -1 || errno != (err)) { fails++; printf("not ok - %s: %ld errno %d\n", what, r_, errno); } } while (0)

static volatile sig_atomic_t got; static void *addr; static double fp;
static void h1(int s) { got = s; fp = 3.0; }
static void h3(int s, siginfo_t *si, void *u) { ucontext_t *uc = u; got = s; addr = (void *)(uintptr_t)si->si_signo;
	uc->uc_mcontext.mc_rip += 2; /* step over ud2 */ }

/* status of a child that runs one faulting action */
static int child(void (*f)(void)) { int st = -1; pid_t p = fork(); if (p == 0) { f(); _exit(42); } waitpid(p, &st, 0); return st; }
static void nullread(void) { *(volatile int *)0; }
static void wrotext(void) { *(volatile char *)(uintptr_t)main = 0; }
static void runstack(void) { char c[16]; memset(c, 0xc3, 16); __asm__ volatile("call *%0" :: "r"(c)); }
static void kernread(void) { *(volatile int *)0xffffffff80100000ul; }
static void ud(void) { __asm__ volatile("ud2"); }
static void cli(void) { __asm__ volatile("cli"); }
static void ret7(void) { _exit(7); }

int main(void) {
	char b[4096]; struct stat st; struct utsname u; int p[2], s, fd; void *m;
	long pg = getpagesize();

	T("uname", uname(&u) == 0 && !strcmp(u.sysname, "FreeBSD") && !strcmp(u.machine, "amd64"));
	T("getcwd", chdir("/etc") == 0 && chdir("..") == 0 && getcwd(b, sizeof b) && !strcmp(b, "/"));
	T("getcwd ERANGE", !getcwd(b, 1) && errno == ERANGE);
	T("fstat console", fstat(1, &st) == 0 && S_ISCHR(st.st_mode));
	T("stat motd", stat("/etc/motd", &st) == 0 && S_ISREG(st.st_mode) && st.st_size == 21);
	E("open ENOENT", open("/nope", O_RDONLY), ENOENT);
	E("open ENOTDIR", open("/etc/motd/x", O_RDONLY), ENOTDIR);
	E("open dir for write", open("/etc", O_WRONLY), EISDIR);
	E("close EBADF", close(99), EBADF);
	E("write EFAULT", write(1, (void *)0x10, 5), EFAULT);
	E("write kernel address", write(1, (void *)0xffffffff80100000ul, 5), EFAULT);
	E("bad syscall", syscall(700), ENOSYS);

	/* hostile scalars must come back as errors, never as a kernel trap */
	static const long bad[] = { 0, 1, -1, 0x7fffffff, 0x80000000l, 0x7ffffffff000, 0x7fffffffffffffff, 0x8000000000000000ul, 0xfffffffffffff000ul };
	static const int nrs[] = { 3, 4, 5, 6, 12, 13, 33, 54, 58, 59, 73, 74, 75, 90, 92, 120, 121, 165, 202, 232, 326, 340, 416, 417, 477, 478, 489, 499, 542, 551, 552, 554, 563, 7, 37 };
	pid_t c;
	for (unsigned i = 0; i < sizeof nrs / sizeof *nrs; i++) {
		if ((c = fork()) != 0) { T("hostile arguments", waitpid(c, &s, 0) == c); continue; }
			for (unsigned x = 0; x < 9; x++) for (unsigned y = 0; y < 9; y++) for (unsigned z = 0; z < 9; z++) {
				if ((nrs[i] == 73 || nrs[i] == 74 || nrs[i] == 477) && y && bad[y] > 0 && bad[y] < UINT32_MAX) continue;
				if (nrs[i] == 37 && (int)bad[x] >= -1 && (int)bad[x] <= 1) continue; /* not init, the own group or everyone */
				syscall(nrs[i], bad[x], bad[y], bad[z], bad[(x + y) % 9], bad[(y + z) % 9], bad[(x + z) % 9]);
			}
		_exit(0);
	}

	/* files */
	fd = open("/tmp/f", O_CREAT | O_RDWR | O_EXCL, 0644);
	T("creat", fd >= 0); E("O_EXCL", open("/tmp/f", O_CREAT | O_EXCL | O_RDWR, 0644), EEXIST);
	for (int i = 0; i < 4096; i++) b[i] = i * 7;
	for (int i = 0; i < 10; i++) T("write 4K+1", write(fd, b, 4096) == 4096 && write(fd, "x", 1) == 1);
	T("lseek", lseek(fd, 4097 * 9, SEEK_SET) == 4097 * 9); memset(b, 0, 4096);
	T("read back", read(fd, b, 4096) == 4096 && b[5] == 35 && b[4095] == (char)(4095 * 7));
	T("size", fstat(fd, &st) == 0 && st.st_size == 40970);
	T("sparse", lseek(fd, 50000, SEEK_SET) == 50000 && write(fd, "z", 1) == 1 && lseek(fd, 49999, SEEK_SET) == 49999 && read(fd, b, 9) == 2 && b[0] == 0 && b[1] == 'z');
	m = mmap(0, 8192, PROT_READ, MAP_PRIVATE, fd, 0); T("mmap file", m != MAP_FAILED && ((char *)m)[5] == 35); munmap(m, 8192);
	close(fd);
	DIR *d = opendir("/etc"); int seen = 0; struct dirent *de; while ((de = readdir(d))) seen += !strcmp(de->d_name, "motd") && de->d_type == DT_REG; closedir(d);
	T("getdirentries", seen == 1);

	/* memory */
	m = mmap(0, 1 << 20, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	T("mmap anon zero", m != MAP_FAILED && ((char *)m)[123456] == 0); ((char *)m)[pg] = 5;
	E("W^X mmap", mmap(0, pg, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_ANON | MAP_PRIVATE, -1, 0), EACCES);
	T("mprotect ro", mprotect(m, 1 << 20, PROT_READ) == 0); E("read into ro page", read(open("/dev/zero", 0), m, 10), EFAULT);
	T("contents kept", ((char *)m)[pg] == 5); T("munmap", munmap(m, 1 << 20) == 0); E("unmapped", write(1, m, 1), EFAULT);
	char *b0 = sbrk(0); T("brk", sbrk(100000) == b0); b0[99999] = 1; T("brk shrink", sbrk(-100000) != (void *)-1);

	/* pipes, vectors */
	T("pipe", pipe(p) == 0); struct iovec v[2] = { { "ab", 2 }, { "cde", 3 } };
	T("writev/read", writev(p[1], v, 2) == 5 && read(p[0], b, 99) == 5 && !memcmp(b, "abcde", 5));
	if ((c = fork()) == 0) { close(p[0]); for (int i = 0; i < 40; i++) write(p[1], b, 1000); _exit(0); }
	close(p[1]); long tot = 0, r; while ((r = read(p[0], b, sizeof b)) > 0) tot += r;
	T("pipe flow control", tot == 40000 && r == 0); waitpid(c, &s, 0); close(p[0]);
	T("EPIPE", pipe(p) == 0 && signal(SIGPIPE, SIG_IGN) != SIG_ERR && close(p[0]) == 0); E("EPIPE write", write(p[1], b, 1), EPIPE); close(p[1]);
	E("wait ECHILD", waitpid(-1, &s, 0), ECHILD);
	T("exit status", (s = child(ret7), WIFEXITED(s) && WEXITSTATUS(s) == 7));

	/* protection faults end the process with the right signal */
	T("null read SEGV", WTERMSIG(child(nullread)) == SIGSEGV); T("text is read-only", WTERMSIG(child(wrotext)) == SIGSEGV);
	T("stack is NX", WTERMSIG(child(runstack)) == SIGSEGV); T("kernel is unreadable", WTERMSIG(child(kernread)) == SIGSEGV);
	T("ud2 ILL", WTERMSIG(child(ud)) == SIGILL); T("cli BUS", WTERMSIG(child(cli)) == SIGBUS);

	/* signals */
	double keep = 1.5; signal(SIGUSR1, h1); kill(getpid(), SIGUSR1); T("handler", got == SIGUSR1 && keep * 2 == fp);
	struct sigaction sa = { .sa_sigaction = h3, .sa_flags = SA_SIGINFO }; sigaction(SIGILL, &sa, 0); got = 0; ud();
	T("SA_SIGINFO + ucontext edit", got == SIGILL && addr == (void *)SIGILL);
	sigset_t set, old; sigemptyset(&set); sigaddset(&set, SIGUSR1); sigprocmask(SIG_BLOCK, &set, &old); got = 0;
	kill(getpid(), SIGUSR1); T("blocked", got == 0); sigprocmask(SIG_SETMASK, &old, 0); T("unblocked", got == SIGUSR1);
	if ((c = fork()) == 0) for (;;) getppid(), read(0, b, 0), waitpid(-1, 0, 0), kill(getpid(), SIGTERM);
	waitpid(c, &s, 0); T("SIGTERM default", WTERMSIG(s) == SIGTERM);

	printf("abi: %d checks, %d failed\n", n, fails);
	return fails != 0;
}
