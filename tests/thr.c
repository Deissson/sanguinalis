/* pthread checks against the FreeBSD personality: every primitive libthr builds on _umtx_op and thr_*. */
#include <errno.h>
#include <sys/types.h>
#include <sys/thr.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int bad, n;
#define T(c) do { n++; if (!(c)) { bad++; printf("FAIL line %d: %s (errno %d)\n", __LINE__, #c, errno); } } while (0)

enum { N = 6, LOOPS = 20000 };
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER, cv2 = PTHREAD_COND_INITIALIZER;
static pthread_rwlock_t rw = PTHREAD_RWLOCK_INITIALIZER;
static pthread_barrier_t bar;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static pthread_key_t key;
static sem_t sem;
static _Thread_local int tls = 7;
static long counter, shared;
static int inits, turn, torn, gone;
static atomic_int hits;

static void init(void) { inits++; }
static void bye(void *v) { hits += (int)(long)v; }

static void *work(void *v) {
	long id = (long)v;
	pthread_once(&once, init);
	pthread_setspecific(key, (void *)1);
	if (tls != 7) torn++;
	tls = id;
	pthread_barrier_wait(&bar);
	for (int i = 0; i < LOOPS; i++) {
		pthread_mutex_lock(&mu);
		counter++;
		pthread_mutex_unlock(&mu);
		if (i % 64 == 0) {
			if (id & 1) {
				pthread_rwlock_wrlock(&rw);
				shared++; sched_yield(); shared++;
				pthread_rwlock_unlock(&rw);
			} else {
				pthread_rwlock_rdlock(&rw);
				if (shared & 1) torn++;
				pthread_rwlock_unlock(&rw);
			}
		}
	}
	for (int r = 0; r < 20; r++) { /* pass a token round */
		pthread_mutex_lock(&mu);
		while (turn % N != id) pthread_cond_wait(&cv, &mu);
		turn++;
		pthread_cond_broadcast(&cv);
		pthread_mutex_unlock(&mu);
	}
	sem_post(&sem);
	if (tls != id) torn++;
	return (void *)(id * 2);
}
static void *sleeper(void *v) { pthread_mutex_lock(&mu); pthread_cond_wait(&cv2, &mu); pthread_mutex_unlock(&mu); return v; }
static void on(int s) { hits += 100; }
static void *spin(void *v) { while (!gone) usleep(1000); return v; }

/* addresses the processor refuses to load must not reach it */
static int refused(void *start, void *tls) {
	static char st[4096]; struct thr_param p = { .start_func = (void (*)(void *))start, .stack_base = st, .stack_size = sizeof st, .tls_base = tls };
	int r = thr_new(&p, sizeof p); usleep(1000); return r && errno == EINVAL; }

int main(void) {
	pthread_t t[N]; void *r; struct timespec ts, t0, t1;
	T(!pthread_barrier_init(&bar, 0, N)); T(!sem_init(&sem, 0, 0)); T(!pthread_key_create(&key, bye));
	for (long i = 0; i < N; i++) T(!pthread_create(&t[i], 0, work, (void *)i));
	for (int i = 0; i < N; i++) T(!sem_wait(&sem));
	for (long i = 0; i < N; i++) { T(!pthread_join(t[i], &r)); T((long)r == i * 2); }
	T(counter == N * LOOPS); T(torn == 0); T(shared == 3 * 2 * ((LOOPS + 63) / 64)); T(turn == 20 * N); T(inits == 1); T(hits == N); T(tls == 7);
	T(refused((void *)(1ul << 63), 0)); T(refused((void *)spin, (void *)(1ul << 63)));
	/* time-outs */
	clock_gettime(CLOCK_MONOTONIC, &t0);
	clock_gettime(CLOCK_REALTIME, &ts); ts.tv_nsec += 30000000; if (ts.tv_nsec >= 1000000000) ts.tv_nsec -= 1000000000, ts.tv_sec++;
	pthread_mutex_lock(&mu); T(pthread_cond_timedwait(&cv, &mu, &ts) == ETIMEDOUT); T(pthread_mutex_trylock(&mu) != 0); pthread_mutex_unlock(&mu);
	T(sem_trywait(&sem) && errno == EAGAIN); T(sem_timedwait(&sem, &ts) && errno == ETIMEDOUT);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	long ms = (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000; T(ms >= 29 && ms < 1000);
	/* one signal wakes one sleeper */
	for (int i = 0; i < 2; i++) pthread_create(&t[i], 0, sleeper, 0);
	usleep(20000); pthread_cond_signal(&cv2); usleep(20000); pthread_cond_signal(&cv2);
	T(!pthread_join(t[0], 0)); T(!pthread_join(t[1], 0));
	/* signals to a thread, detached threads, many short ones */
	signal(SIGUSR1, on); pthread_create(&t[0], 0, spin, 0); usleep(5000); T(!pthread_kill(t[0], SIGUSR1)); usleep(20000); T(hits == N + 100); gone = 1; T(!pthread_join(t[0], 0));
	for (int i = 0; i < 200; i++) { T(!pthread_create(&t[0], 0, spin, 0)); T(!pthread_join(t[0], 0)); }
	printf("thr: %d checks, %d failed\n", n, bad); fflush(stdout);
	pthread_exit(0); /* the last thread ends the process with status 0 */
}
