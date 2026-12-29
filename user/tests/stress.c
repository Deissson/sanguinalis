/* Preemption, isolation and leak test: children that never yield mutate private data, heap and stack while
 * writing to pipes; afterwards every physical page must be back. */
#include <sanguinalis.h>

enum { KIDS = 8, WORDS = 32768, ROUNDS = 6 };
static int data[4096];
static volatile uint64_t spin;

static int kid(int id, int out)
{
	int stack[2048], *heap = malloc(WORDS * sizeof *heap);
	if (!heap)
		return 1;
	for (int r = 0; r < ROUNDS; r++) {
		for (int i = 0; i < WORDS; i++)
			heap[i] = i * id + r;
		for (int i = 0; i < 4096; i++)
			data[i] = i ^ id << 16;
		for (int i = 0; i < 2048; i++)
			stack[i] = -i * id;
		for (uint64_t t = nanotime(); nanotime() - t < 8000000;) /* longer than a time slice */
			for (int i = 0; i < 1000; i++)
				spin += id;
		for (int i = 0; i < WORDS; i++)
			if (heap[i] != i * id + r)
				return 2;
		for (int i = 0; i < 4096; i++)
			if (data[i] != (i ^ id << 16))
				return 3;
		for (int i = 0; i < 2048; i++)
			if (stack[i] != -i * id)
				return 4;
		unsigned char msg[256];
		memset(msg, id, sizeof msg);
		if (write(out, msg, sizeof msg) != sizeof msg)
			return 5;
	}
	return 0;
}

static int round_(void)
{
	int p[2], bad = 0, got[KIDS + 1] = { 0 }, st;
	if (pipe(p) < 0)
		return 1;
	for (int id = 1; id <= KIDS; id++) {
		pid_t c = fork();
		if (c < 0)
			return 1;
		if (!c) {
			close(p[0]);
			_exit(kid(id, p[1]));
		}
	}
	close(p[1]);
	unsigned char b[256];
	for (ssize_t n; (n = read(p[0], b, sizeof b)) > 0;)
		for (int i = 0; i < n; i++)
			got[b[i] <= KIDS ? b[i] : 0]++;
	close(p[0]);
	while (waitpid(-1, &st, 0) > 0)
		if (st) {
			printf("child status %x\n", st);
			bad++;
		}
	for (int id = 1; id <= KIDS; id++)
		bad += got[id] != ROUNDS * 256;
	return bad + (got[0] != 0) + (data[1] != 0);
}

int main(void)
{
	/* a child that never makes a system call must not stop the others */
	pid_t hog = fork();
	if (!hog)
		for (;;)
			spin++;
	uint64_t t = nanotime();
	nanosleep_ns(20000000);
	t = nanotime() - t;
	printf("hog: slept %lu ms\n", t / 1000000);
	int bad = t > 500000000;
	kill(hog, 9);
	waitpid(hog, 0, 0);

	struct sysinfo a, b;
	bad += round_(); /* the first round may grow page tables of this process */
	sysinfo(&a);
	for (int i = 0; i < 3; i++)
		bad += round_();
	for (int i = 0; i < 200; i++) { /* exec and exit */
		if (!fork()) {
			execve("/bin/true", (char *[]){ "true", 0 }, environ);
			_exit(1);
		}
		waitpid(-1, 0, 0);
	}
	sysinfo(&b);
	printf("frames before %lu after %lu of %lu\n", a.used / 4096, b.used / 4096, b.ram / 4096);
	bad += a.used != b.used;
	printf("stress: %s\n", bad ? "FAILED" : "ok");
	return bad != 0;
}
