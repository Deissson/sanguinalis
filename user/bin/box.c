/* The core tools in one program, chosen by argv[0]. */
#include <sanguinalis.h>

static const char *me;
static int fail(const char *what)
{
	dprintf(2, "%s: %s: %s\n", me, what, strerror(errno));
	return 1;
}
static int copy(int in, int out)
{
	static char b[16384];
	ssize_t n;
	while ((n = read(in, b, sizeof b)) > 0)
		for (ssize_t o = 0, w; o < n; o += w)
			if ((w = write(out, b + o, n - o)) < 0)
				return -1;
	return n;
}

static int echo(int c, char **v)
{
	int nl = !(c > 1 && !strcmp(v[1], "-n"));
	for (int i = 2 - nl; i < c; i++)
		printf(i + 1 < c ? "%s " : "%s", v[i]);
	if (nl)
		write(1, "\n", 1);
	return 0;
}
static int cat(int c, char **v)
{
	int r = 0;
	if (c < 2)
		return copy(0, 1) < 0 ? fail("read") : 0;
	for (int i = 1; i < c; i++) {
		int fd = open(v[i], O_RDONLY);
		if (fd < 0 || copy(fd, 1) < 0)
			r = fail(v[i]);
		close(fd);
	}
	return r;
}
static int tinted(void) /* a terminal emulator that announced itself */
{
	for (char **e = environ; e && *e; e++)
		if (!strncmp(*e, "TERM=", 5))
			return 1;
	return 0;
}
static int ls(int c, char **v)
{
	int l = c > 1 && !strcmp(v[1], "-l"), r = 0, tint = tinted();
	static struct dirent d[64];
	for (int i = 1 + l; i < c || i == 1 + l; i++) {
		const char *p = i < c ? v[i] : ".";
		struct stat st;
		char f[160];
		ssize_t n;
		int fd = open(p, O_RDONLY);
		if (fd < 0 || fstat(fd, &st) < 0) {
			r = fail(p);
			continue;
		}
		if (st.mode >> 12 != S_IFDIR)
			printf(l ? "- %10lu %s\n" : "%.0lu%s\n", st.size, p);
		else
			while ((n = readdir(fd, d, sizeof d)) > 0)
				for (struct dirent *e = d; (char *)e < (char *)d + n; e++) {
					const char *on = tint && e->kind == S_IFDIR ? "\033[94m" : tint && e->kind == S_IFCHR ? "\033[33m" : "", *off = *on ? "\033[0m" : "";
					snprintf(f, sizeof f, "%s/%s", p, e->name);
					if (!l)
						printf("%s%s%s\n", on, e->name, off);
					else if (stat(f, &st) < 0)
						r = fail(f);
					else
						printf("%c %10lu %s%s%s\n", ".pc.d...-...s"[st.mode >> 12 & 15], st.size, on, e->name, off);
				}
		close(fd);
	}
	return r;
}
static int pwd(int c, char **v)
{
	char b[512];
	if (!getcwd(b, sizeof b))
		return fail("getcwd");
	printf("%s\n", b);
	return 0;
}
static int uname(int c, char **v)
{
	printf("Sanguinalis 0.3 x86_64\n");
	return 0;
}
static int wc(int c, char **v)
{
	static char b[4096];
	unsigned long lines = 0, bytes = 0;
	for (ssize_t n; (n = read(0, b, sizeof b)) > 0; bytes += n)
		for (ssize_t i = 0; i < n; i++)
			lines += b[i] == '\n';
	printf("%lu %lu\n", lines, bytes);
	return 0;
}
static int killcmd(int c, char **v)
{
	int sig = c > 2 && v[1][0] == '-' ? atoi(v[1] + 1) : 15;
	return c < 2 ? 2 : kill(atoi(v[c - 1]), sig) < 0 ? fail(v[c - 1]) : 0;
}
static int each(int c, char **v, int (*f)(const char *))
{
	int r = 0;
	for (int i = 1; i < c; i++)
		if (f(v[i]) < 0)
			r = fail(v[i]);
	return r;
}
static int mkdircmd(int c, char **v) { return each(c, v, mkdir); }
static int rm(int c, char **v) { return each(c, v, unlink); }
static int mv(int c, char **v) { return c != 3 ? 2 : rename(v[1], v[2]) < 0 ? fail(v[1]) : 0; }
static int cp(int c, char **v)
{
	int in = c == 3 ? open(v[1], O_RDONLY) : -1, out;
	if (in < 0)
		return fail(c == 3 ? v[1] : "usage: cp from to");
	if ((out = open(v[2], O_WRONLY | O_CREAT | O_TRUNC)) < 0 || copy(in, out) < 0)
		return fail(v[2]);
	return 0;
}
static int synccmd(int c, char **v) { return sync() < 0 ? fail("sync") : 0; }
/* events: print input events until Escape is released */
static int events(int c, char **v)
{
	static const char *name[] = { "?", "key", "button", "rel", "abs", "wheel" };
	struct input_event e;
	int fd = open("/dev/input0", O_RDONLY);
	if (fd < 0)
		return fail("/dev/input0");
	printf("events: ready\n");
	while (read(fd, &e, sizeof e) == sizeof e) {
		printf("%s %x %d %d\n", name[e.type < 6 ? e.type : 0], e.code, e.x, e.y);
		if (e.type == EV_KEY && e.code == 0x29 && !e.x)
			return 0;
	}
	return 1;
}
static double sine(double x) /* x in turns */
{
	x -= (long)x;
	x = (x > 0.75 ? x - 1 : x > 0.25 ? 0.5 - x : x) * 6.283185307179586;
	double y = x * x;
	return x * (1 - y / 6 * (1 - y / 20 * (1 - y / 42 * (1 - y / 72))));
}
static int tone(int c, char **v) /* tone [hertz [milliseconds [volume 0-256]]] */
{
	static int16_t b[960][2];
	int hz = c > 1 ? atoi(v[1]) : 440, left = (c > 2 ? atoi(v[2]) : 500) * 48, fd = open("/dev/audio0", O_WRONLY);
	struct audioctl a;
	if (fd < 0 || ioctl(fd, AUDIOGET, &a) < 0)
		return fail("/dev/audio0");
	if (c > 3)
		a.volume = atoi(v[3]), ioctl(fd, AUDIOSET, &a);
	for (long t = 0; left > 0; left -= 960) {
		int n = left < 960 ? left : 960;
		for (int i = 0; i < n; i++, t++)
			b[i][0] = b[i][1] = 16000 * sine((double)t * hz / 48000);
		for (ssize_t o = 0, w; o < n * 4; o += w)
			if ((w = write(fd, (char *)b + o, n * 4 - o)) < 0)
				return fail("write");
	}
	do /* until it has been heard */
		nanosleep_ns(20000000);
	while (ioctl(fd, AUDIOGET, &a) == 0 && a.waiting);
	nanosleep_ns(a.delay * 1000000ull / 192);
	ioctl(fd, AUDIOGET, &a);
	printf("tone: %d Hz on %s, late %u\n", hz, a.kind ? "hda" : "nothing", a.late);
	return 0;
}
static int rec(int c, char **v) /* rec [milliseconds]: raw samples of everything being played, silence skipped */
{
	static int16_t b[4096];
	int left = (c > 1 ? atoi(v[1]) : 1000) * 192, fd = open("/dev/audio0", O_RDONLY), on = 0;
	ssize_t n;
	if (fd < 0)
		return fail("/dev/audio0");
	while (left > 0 && (n = read(fd, b, left < (int)sizeof b ? left : sizeof b)) > 0) {
		ssize_t i = 0;
		while (!on && i < n / 2 && !b[i])
			i++;
		if (i < n / 2)
			on = 1, left -= n - i * 2, write(1, b + i, n - i * 2);
	}
	return 0;
}
static int poweroff(int c, char **v) { return reboot(1) < 0 ? fail("poweroff") : 0; }
static int rebootcmd(int c, char **v) { return reboot(0) < 0 ? fail("reboot") : 0; }
static int cmp(int c, char **v)
{
	static char buf[2][4096];
	int a = c == 3 ? open(v[1], O_RDONLY) : -1, b = c == 3 ? open(v[2], O_RDONLY) : -1;
	if (a < 0 || b < 0)
		return fail(c != 3 ? "usage: cmp a b" : a < 0 ? v[1] : v[2]);
	for (long at = 0;;) {
		ssize_t n = read(a, buf[0], 4096), m = read(b, buf[1], 4096);
		for (ssize_t i = 0; i < n || i < m; i++)
			if (i >= n || i >= m || buf[0][i] != buf[1][i]) {
				printf("%s %s differ at byte %ld\n", v[1], v[2], at + i);
				return 1;
			}
		if (n <= 0)
			return 0;
		at += n;
	}
}
static int sleepcmd(int c, char **v) { return c < 2 ? 2 : nanosleep_ns(strtol(v[1], 0, 10) * 1000000000ul) < 0; }
static int truecmd(int c, char **v) { return 0; }
static int falsecmd(int c, char **v) { return 1; }

static const struct { const char *name; int (*fn)(int, char **); } tools[] = {
	{ "echo", echo }, { "cat", cat }, { "ls", ls }, { "pwd", pwd }, { "uname", uname }, { "wc", wc }, { "kill", killcmd },
	{ "mkdir", mkdircmd }, { "rm", rm }, { "mv", mv }, { "cp", cp }, { "sync", synccmd }, { "sleep", sleepcmd },
	{ "true", truecmd }, { "false", falsecmd }, { "cmp", cmp }, { "events", events }, { "tone", tone }, { "rec", rec },
	{ "poweroff", poweroff }, { "reboot", rebootcmd },
};

int main(int argc, char **argv)
{
	me = strrchr(argv[0], '/') ? strrchr(argv[0], '/') + 1 : argv[0];
	if (!strcmp(me, "box")) { /* no name: list them (scripts/image.sh links each one) */
		for (unsigned i = 0; i < sizeof tools / sizeof *tools; i++)
			printf("%s\n", tools[i].name);
		return 0;
	}
	for (unsigned i = 0; i < sizeof tools / sizeof *tools; i++)
		if (!strcmp(me, tools[i].name))
			return tools[i].fn(argc, argv);
	dprintf(2, "box: no tool named %s\n", me);
	return 127;
}
