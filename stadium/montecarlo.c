/*
 * montecarlo.c - 기대 타율 (같은 스윙을 seed만 바꿔 수천 번)     담당: C
 *
 * 게임 중: 작업 스레드 1개를 코어 3에 고정한다 (코어 1·2는 baseball·렌더링이 쓴다).
 *          mc_request()로 일을 받고, 끝나면 mc_result()로 화면에 넘긴다. 렌더 루프는 기다리지 않는다.
 * 실험 4:  ./stadium --bench → 스레드 1·2·3개(코어 1~3에 하나씩 고정)로 초당 시뮬레이션 횟수 출력.
 *          화면 없이 돈다. 게임과 동시에 돌리지 않는다.
 *
 * sim_swing()은 sim.c의 static 난수 상태(rng_state)를 쓰므로 스레드 여러 개에서 동시에 부르면
 * 결과가 섞인다. --bench 전에 B와 상의해서 sim_swing을 스레드 안전하게(상태를 인자로) 바꾸거나,
 * 스레드마다 sim.c의 상태를 분리한다. ← 실험 4의 함정, 면담 설명 포인트
 */
#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include "stadium.h"

#define MC_N		10000	/* 한 번 요청에 시뮬레이션 수 */

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;

static struct {
	int pending;		/* 새 요청 있음 */
	int32_t pitch, err_ms;
	uint32_t clicks;
	int ready;		/* 새 결과 있음 */
	float avg;
} q;

static void *worker(void *arg)
{
	(void)arg;
	/*
	 * TODO(C):
	 *  for (;;) {
	 *    lock; while (!q.pending) pthread_cond_wait(&cv, &mu); 요청 복사; q.pending = 0; unlock
	 *    hits = 0; for (s = 1..MC_N) { sim_swing(...s...); R_SINGLE~R_HOMER면 hits++ }
	 *       (계산 중에 새 요청이 오면 중간에 그만두고 새 것부터 해도 된다)
	 *    lock; q.avg = hits / MC_N; q.ready = 1; unlock
	 *  }
	 */
	return NULL;
}

void mc_start(void)
{
	/*
	 * TODO(C):
	 *  pthread_create(&th, NULL, worker, NULL)
	 *  cpu_set_t set; CPU_ZERO(&set); CPU_SET(3, &set);
	 *  pthread_setaffinity_np(th, sizeof(set), &set)   ← 노트북에서 실패해도 무시
	 */
	(void)worker;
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

int mc_bench(void)
{
	/*
	 * TODO(C): 실험 4
	 *  nthreads = 1, 2, 3 각각:
	 *    스레드 i를 코어 (1 + i)에 고정, 각자 고정 횟수(예: 200,000번) sim_swing
	 *    clock_gettime(CLOCK_MONOTONIC)으로 전체 시간 → 초당 횟수, 1스레드 대비 가속비
	 *  printf("threads=%d sims_per_s=%.0f speedup=%.2f\n", ...)
	 *  vcgencmd get_throttled 결과도 같이 기록한다 (docs/experiments.md)
	 */
	fprintf(stderr, "bench: not implemented yet (TODO(C) in montecarlo.c)\n");
	return 1;
}
