/*
 * screen.c - 게임 스레드 ↔ 렌더 스레드 우편함                 담당: A
 *
 * 공유 데이터는 아래 box 하나. 모든 접근은 mu를 잡고 한다.
 *   - 게임 → 렌더: ev에 덮어쓰고 ev_new = 1. 화면은 최신 상태만 필요해서 이전 것은 버린다.
 *   - 렌더 → 게임: anim_seq/anim_ms, done_seq를 쓰고 pthread_cond_broadcast.
 *
 * 게임 스레드는 재생이 끝날 때까지 잠들어야 하므로 mutex + condvar를 쓴다.
 * 렌더 스레드는 잠그고 복사만 한 뒤 바로 놓는다 (수 µs).
 * condvar 시계는 CLOCK_MONOTONIC (CLOCK_REALTIME은 NTP 보정에 따라 일찍/늦게 깰 수 있다).
 */
#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <time.h>

#include "screen.h"

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv;

static struct {
	int enabled;
	int quit;
	int ev_new;
	struct screen_event ev;
	uint32_t anim_seq, anim_ms;	/* 렌더가 알려 온 재생 시간 */
	uint32_t done_seq;		/* 재생이 끝난 타석 */
} box;

void screen_init(void)
{
	pthread_condattr_t a;

	pthread_condattr_init(&a);
	pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
	pthread_cond_init(&cv, &a);
	pthread_condattr_destroy(&a);
}

void screen_set_enabled(int on)
{
	pthread_mutex_lock(&mu);
	box.enabled = on;
	pthread_cond_broadcast(&cv);	/* 화면이 꺼지면 기다리던 게임 스레드를 놓아 준다 */
	pthread_mutex_unlock(&mu);
}

void screen_request_quit(void)
{
	pthread_mutex_lock(&mu);
	box.quit = 1;
	pthread_cond_broadcast(&cv);
	pthread_mutex_unlock(&mu);
}

int screen_quit_requested(void)
{
	int q;

	pthread_mutex_lock(&mu);
	q = box.quit;
	pthread_mutex_unlock(&mu);
	return q;
}

/* ---------------- 게임 스레드 쪽 ---------------- */

/* 이벤트를 우편함에 넣는다. hit은 EV_HIT일 때만 복사 (13KB) */
static void post(const struct screen_event *e, const struct hit *h)
{
	pthread_mutex_lock(&mu);
	if (box.enabled) {
		box.ev.type = e->type;
		box.ev.seq = e->seq;
		box.ev.batter = e->batter;
		box.ev.pitch = e->pitch;
		box.ev.err_ms = e->err_ms;
		box.ev.clicks = e->clicks;
		box.ev.result = e->result;
		if (h)
			memcpy(&box.ev.hit, h, sizeof(*h));
		box.ev_new = 1;
	}
	pthread_mutex_unlock(&mu);
}

void screen_ready(uint32_t seq, int batter)
{
	struct screen_event e = { .type = EV_READY, .seq = seq, .batter = batter };

	post(&e, NULL);
}

void screen_hit(uint32_t seq, int batter, enum pitch p, long err_ms, unsigned clicks,
		const struct hit *h)
{
	struct screen_event e = {
		.type = EV_HIT, .seq = seq, .batter = batter,
		.pitch = p, .err_ms = (int32_t)err_ms, .clicks = clicks, .result = h->r,
	};

	post(&e, h);
}

void screen_miss(uint32_t seq, int batter, enum result r)
{
	struct screen_event e = { .type = EV_MISS, .seq = seq, .batter = batter, .result = r };

	post(&e, NULL);
}

static void deadline_after(struct timespec *ts, int ms)
{
	clock_gettime(CLOCK_MONOTONIC, ts);
	ts->tv_sec += ms / 1000;
	ts->tv_nsec += (long)(ms % 1000) * 1000000L;
	if (ts->tv_nsec >= 1000000000L) {
		ts->tv_sec++;
		ts->tv_nsec -= 1000000000L;
	}
}

void screen_wait_anim(uint32_t seq, int first_ms)
{
	struct timespec dl;

	pthread_mutex_lock(&mu);
	/* 1단계: 렌더가 이벤트를 꺼내 재생 시간을 알려 줄 때까지 (보통 한 프레임 = 16ms) */
	deadline_after(&dl, first_ms);
	while (box.enabled && !box.quit && box.anim_seq != seq)
		if (pthread_cond_timedwait(&cv, &mu, &dl) == ETIMEDOUT)
			break;
	/* 2단계: 재생 끝까지. 렌더가 멈춰도 재생 시간 + 2초 뒤에는 반드시 돌아온다 */
	if (box.enabled && !box.quit && box.anim_seq == seq) {
		deadline_after(&dl, (int)box.anim_ms + SCREEN_GRACE_MS);
		while (box.enabled && !box.quit && box.done_seq != seq)
			if (pthread_cond_timedwait(&cv, &mu, &dl) == ETIMEDOUT)
				break;
	}
	pthread_mutex_unlock(&mu);
}

/* ---------------- 렌더 스레드 쪽 ---------------- */

int screen_poll(struct screen_event *out)
{
	int r;

	pthread_mutex_lock(&mu);
	r = box.ev_new;
	if (r) {
		*out = box.ev;
		box.ev_new = 0;
	}
	pthread_mutex_unlock(&mu);
	return r;
}

void screen_anim_len(uint32_t seq, uint32_t ms)
{
	pthread_mutex_lock(&mu);
	box.anim_seq = seq;
	box.anim_ms = ms;
	pthread_cond_broadcast(&cv);
	pthread_mutex_unlock(&mu);
}

void screen_anim_done(uint32_t seq)
{
	pthread_mutex_lock(&mu);
	box.done_seq = seq;
	pthread_cond_broadcast(&cv);
	pthread_mutex_unlock(&mu);
}
