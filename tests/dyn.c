/* Dynamically linked FreeBSD test: rtld, TLS, dlsym, copy-on-write fork, poll/select/kqueue, terminals, time. */
#include <sys/param.h>
#include <sys/event.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

static int n, fails;
static void t(const char *s, int ok) { n++; if (!ok) { fails++; printf("FAIL %s (errno %d)\n", s, errno); } }
static __thread int tls = 41;
static int data = 7;
static volatile int hits;
static void h(int s) { hits += s; }
static double ms(void) { struct timespec a; clock_gettime(CLOCK_MONOTONIC, &a); return a.tv_sec * 1e3 + a.tv_nsec / 1e6; }

int main(void) {
	int p[2], s; char b[256]; pid_t c;
	t("tls", ++tls == 42);
	t("dlsym", dlsym(RTLD_DEFAULT, "strlen") != 0);

	/* copy-on-write: parent and children see private data, stack and heap, and one shared page */
	int *heap = malloc(1 << 20), *shared = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0), local = 5;
	for (int i = 0; i < 1 << 18; i++) heap[i] = i;
	for (int k = 1; k <= 4; k++) if (fork() == 0) {
		data += k; local += k; for (int i = 0; i < 1 << 18; i++) heap[i] += k;
		int ok = data == 7 + k && local == 5 + k; for (int i = 0; i < 1 << 18; i++) ok &= heap[i] == i + k;
		shared[k] = k; _exit(ok ? k : 99);
	}
	int sum = 0; while (wait(&s) > 0) sum += WEXITSTATUS(s);
	t("fork children", sum == 10); t("parent unchanged", data == 7 && local == 5 && heap[1000] == 1000);
	t("MAP_SHARED", shared[1] + shared[2] + shared[3] + shared[4] == 10);
	if ((c = vfork()) == 0) { execl("/usr/bin/env", "env", "-i", "/bin/sh", "-c", "exit 9", (char *)0); _exit(1); }
	t("vfork + exec env sh", waitpid(c, &s, 0) == c && WEXITSTATUS(s) == 9);

	/* readiness */
	t("pipe", pipe(p) == 0); struct pollfd f[2] = { { p[0], POLLIN, 0 }, { p[1], POLLOUT, 0 } };
	t("poll out", poll(f, 2, -1) == 1 && f[0].revents == 0 && f[1].revents == POLLOUT);
	double a = ms(); t("poll timeout", poll(f, 1, 50) == 0 && ms() - a >= 50 && ms() - a < 2000);
	int kq = kqueue(); struct kevent e; EV_SET(&e, p[0], EVFILT_READ, EV_ADD, 0, 0, (void *)77);
	t("kevent add", kevent(kq, &e, 1, 0, 0, 0) == 0); struct timespec z = { 0, 0 };
	t("kevent idle", kevent(kq, 0, 0, &e, 1, &z) == 0); write(p[1], "x", 1);
	t("kevent read", kevent(kq, 0, 0, &e, 1, 0) == 1 && e.ident == (uintptr_t)p[0] && e.udata == (void *)77);
	fd_set r; FD_ZERO(&r); FD_SET(p[0], &r); t("select", select(p[0] + 1, &r, 0, 0, 0) == 1 && FD_ISSET(p[0], &r));
	EV_SET(&e, 1, EVFILT_TIMER, EV_ADD, 0, 20, 0); read(p[0], b, 1);
	t("kevent timer", kevent(kq, &e, 1, &e, 1, 0) == 1 && e.filter == EVFILT_TIMER); close(kq);
	fcntl(p[0], F_SETFL, O_NONBLOCK); t("O_NONBLOCK", read(p[0], b, 1) == -1 && errno == EAGAIN); fcntl(p[0], F_SETFL, 0);

	/* a signal ends a wait early unless SA_RESTART */
	struct sigaction sa = { .sa_handler = h }; sigaction(SIGUSR1, &sa, 0);
	if ((c = fork()) == 0) { usleep(20000); kill(getppid(), SIGUSR1); _exit(0); }
	t("EINTR", read(p[0], b, 1) == -1 && errno == EINTR && hits == SIGUSR1); waitpid(c, 0, 0);
	sa.sa_flags = SA_RESTART; sigaction(SIGUSR1, &sa, 0);
	if ((c = fork()) == 0) { usleep(20000); kill(getppid(), SIGUSR1); usleep(20000); write(p[1], "r", 1); _exit(0); }
	t("SA_RESTART", read(p[0], b, 1) == 1 && b[0] == 'r' && hits == 2 * SIGUSR1); waitpid(c, 0, 0);

	/* pseudo-terminal: line editing, echo, ^C, raw mode */
	int m = posix_openpt(O_RDWR), sl; struct termios tm; struct winsize w = { 30, 100, 0, 0 };
	t("openpt", m >= 0 && grantpt(m) == 0 && unlockpt(m) == 0 && ptsname(m)); sl = open(ptsname(m), O_RDWR);
	t("slave", sl >= 0 && isatty(sl) && tcgetattr(sl, &tm) == 0 && tm.c_lflag & ICANON);
	t("winsize", ioctl(m, TIOCSWINSZ, &w) == 0 && ioctl(sl, TIOCGWINSZ, &w) == 0 && w.ws_col == 100);
	write(m, "hex\177llo\r", 8); memset(b, 0, sizeof b); t("canonical", read(sl, b, 99) == 6 && !strcmp(b, "hello\n"));
	memset(b, 0, sizeof b); t("echo", read(m, b, 99) > 0 && !strncmp(b, "hex\b \bllo\r\n", 11));
	cfmakeraw(&tm); tcsetattr(sl, TCSANOW, &tm); write(m, "q", 1); t("raw", read(sl, b, 9) == 1 && b[0] == 'q');
	t("time moves", (a = ms(), usleep(10000), ms() - a >= 10));

	/* sockets over loopback */
	struct sockaddr_in sa4 = { .sin_len = 16, .sin_family = AF_INET, .sin_port = htons(7), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) }, peer; socklen_t sl4 = sizeof peer;
	int ls = socket(AF_INET, SOCK_STREAM, 0), cs = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), as, one = 1;
	t("listen", setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, 4) == 0 && bind(ls, (void *)&sa4, 16) == 0 && listen(ls, 5) == 0);
	t("connect", connect(cs, (void *)&sa4, 16) == 0 && (as = accept(ls, (void *)&peer, &sl4)) >= 0 && sl4 == 16 && peer.sin_addr.s_addr == sa4.sin_addr.s_addr);
	struct pollfd pf = { as, POLLIN, 0 }; t("socket poll", poll(&pf, 1, 0) == 0 && write(cs, "tcp", 3) == 3 && poll(&pf, 1, 1000) == 1);
	memset(b, 0, sizeof b); t("tcp", recv(as, b, 99, 0) == 3 && !strcmp(b, "tcp") && shutdown(cs, SHUT_WR) == 0 && read(as, b, 9) == 0);
	int us = socket(AF_INET, SOCK_DGRAM, 0), vs = socket(AF_INET, SOCK_DGRAM, 0); sl4 = 16;
	t("udp", bind(us, (void *)&sa4, 16) == 0 && sendto(vs, "dgram", 5, 0, (void *)&sa4, 16) == 5 && recvfrom(us, b, 99, 0, (void *)&peer, &sl4) == 5
		&& getsockname(vs, (void *)&sa4, &sl4) == 0 && sa4.sin_port == peer.sin_port);

	printf("dyn: %d checks, %d failed\n", n, fails);
	return fails != 0;
}
