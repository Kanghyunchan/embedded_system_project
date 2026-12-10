/*
 * montecarlo.c - 기대 타율 (같은 스윙을 seed만 바꿔 1만 번)      담당: C
 *
 * "이번 타구가 운이었나 실력이었나": 같은 (구종, 오차, 클릭 수)로 잡음 seed만 바꿔
 * MC_N번 다시 시뮬레이션해서 안타가 된 비율을 화면에 띄운다.
 *
 * 게임 중: 작업 스레드 1개를 코어 3에 고정한다 (코어 0 커널, 1 게임, 2 렌더링).
 *          렌더 루프는 mc_request()로 일을 맡기고 mc_result()로 결과만 가져간다. 절대 기다리지 않는다.
 * 실험 4:  ./stadium --bench → 스레드 1·2·3개(코어 1~3에 하나씩 고정)로 초당 시뮬레이션 수와 가속비.
 *          화면 없이 돈다. 게임과 동시에 돌리지 않는다.
 *
 * 스레드 안전: sim_swing()은 난수 상태를 지역 변수로 쓰고(seed 인자), 결과는 호출한 쪽의
 * struct hit에 쓴다. 전역 상태가 없어서 여러 스레드가 동시에 불러도 섞이지 않는다 (B, PR #5).
 */
#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <time.h>
#include "stadium.h"

#define MC_N		10000	/* 한 번 요청에 시뮬레이션 수 */
#define MC_CHECK	500	/* 이만큼마다 새 요청이 왔는지 확인 (오면 지금 계산은 버림) */
#define BENCH_N		50000	/* --bench: 스레드 하나가 돌리는 횟수 (파이에서 몇 초) */

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;

/* 렌더 스레드 ↔ 작업 스레드가 주고받는 것은 이 작은 구조체뿐. 항상 mu를 잡고 접근 */
static struct {
	int pending;		/* 새 요청 있음 */
	int32_t pitch, err_ms;
	uint32_t clicks;
	int ready;		/* 새 결과 있음 */
	float avg;
} q;

static int is_hit(int32_t r)
{
	return r == R_SINGLE || r == R_DOUBLE || r == R_TRIPLE || r == R_HOMER;
}

/* 지금 스레드(또는 th)를 코어 하나에 고정. 노트북 등에서 실패하면 0 */
static int pin(pthread_t th, int cpu)
{
	cpu_set_t set;

	CPU_ZERO(&set);
	CPU_SET(cpu, &set);
	return pthread_setaffinity_np(th, sizeof(set), &set) == 0;
}

static void *worker(void *arg)
{
	static struct hit h;	/* 약 13KB: 스레드 스택 대신 static (이 스레드만 쓴다) */

	(void)arg;
	for (;;) {
		int32_t pitch, err;
		uint32_t clicks;
		int hits = 0, n, aborted = 0;

		/* 1. 요청이 올 때까지 잠든다 (CPU를 쓰지 않음). 깨면 요청을 복사하고 바로 락을 푼다 */
		pthread_mutex_lock(&mu);
		while (!q.pending)
			pthread_cond_wait(&cv, &mu);
		pitch = q.pitch;
		err = q.err_ms;
		clicks = q.clicks;
		q.pending = 0;
		pthread_mutex_unlock(&mu);

		/* 2. 계산은 락 밖에서. 락을 잡고 계산하면 렌더 루프의 mc_result()가 기다려 화면이 끊긴다 */
		for (n = 1; n <= MC_N; n++) {
			sim_swing((enum pitch)pitch, err, clicks, (unsigned)n, &h);
			hits += is_hit(h.r);

			/* 계산 중에 다음 타구가 오면 지난 타구의 결과는 필요 없다 → 그만두고 새 요청부터 */
			if (n % MC_CHECK == 0) {
				pthread_mutex_lock(&mu);
				aborted = q.pending;
				pthread_mutex_unlock(&mu);
				if (aborted)
					break;
			}
		}
		if (aborted)
			continue;

		/* 3. 결과를 넣고 표시. 렌더 루프가 다음 프레임에 가져간다 */
		pthread_mutex_lock(&mu);
		q.avg = (float)hits / MC_N;
		q.ready = 1;
		pthread_mutex_unlock(&mu);
	}
	return NULL;
}

void mc_start(void)
{
	pthread_t th;

	if (pthread_create(&th, NULL, worker, NULL) != 0) {
		fprintf(stderr, "montecarlo: thread failed, no expected average\n");
		return;
	}
	pthread_detach(th);	/* 프로세스가 끝날 때 같이 끝난다. join할 일이 없다 */
	if (!pin(th, 3))
		fprintf(stderr, "montecarlo: core 3 pin failed (ignored)\n");
}

void mc_request(int32_t pitch, int32_t err_ms, uint32_t clicks)
{
	pthread_mutex_lock(&mu);
	q.pitch = pitch;
	q.err_ms = err_ms;
	q.clicks = clicks;
	q.pending = 1;
	q.ready = 0;
	pthread_cond_signal(&cv);
	pthread_mutex_unlock(&mu);
}

int mc_result(float *avg)
{
	int r;

	pthread_mutex_lock(&mu);	/* 렌더 루프에서 부르므로 짧게만 잡는다 */
	r = q.ready;
	if (r) {
		*avg = q.avg;
		q.ready = 0;
	}
	pthread_mutex_unlock(&mu);
	return r;
}

/* ---------------- 실험 4: --bench ---------------- */

struct bench_arg {
	int cpu;		/* 고정할 코어 */
	int pinned;		/* 고정 성공 여부 */
	int hits;		/* 최적화로 계산이 지워지지 않게 결과를 쓴다 */
};

static void *bench_worker(void *p)
{
	struct bench_arg *a = p;
	static __thread struct hit h;	/* 스레드마다 따로 (스택 대신) */

	a->pinned = pin(pthread_self(), a->cpu);
	for (int n = 1; n <= BENCH_N; n++) {
		/* 오차를 바꿔 가며: 땅볼·뜬공·홈런이 섞여야 실제 게임과 비슷한 계산량 */
		sim_swing(n & 1 ? PITCH_CURVE : PITCH_FAST, (long)(n % 301) - 150, 2 + n % 4,
			  (unsigned)n, &h);
		a->hits += is_hit(h.r);
	}
	return NULL;
}

static double now_s(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

int mc_bench(void)
{
	double base = 0;

	printf("# 실험 4: 스레드 i를 코어 (1 + i)에 고정, 스레드마다 %d번 sim_swing\n", BENCH_N);
	printf("# 측정 전후 vcgencmd measure_temp, get_throttled 를 같이 기록할 것\n");
	for (int nt = 1; nt <= 3; nt++) {
		pthread_t th[3];
		struct bench_arg a[3] = { 0 };
		double t0, dt, rate;
		int pinned = 1;

		t0 = now_s();
		for (int i = 0; i < nt; i++) {
			a[i].cpu = 1 + i;
			pthread_create(&th[i], NULL, bench_worker, &a[i]);
		}
		for (int i = 0; i < nt; i++) {
			pthread_join(th[i], NULL);
			pinned &= a[i].pinned;
		}
		dt = now_s() - t0;
		rate = (double)BENCH_N * nt / dt;
		if (nt == 1)
			base = rate;
		printf("threads=%d sims_per_s=%.0f speedup=%.2f time=%.2fs%s\n",
		       nt, rate, rate / base, dt, pinned ? "" : "  (core pin failed)");
		fflush(stdout);
	}
	return 0;
}
