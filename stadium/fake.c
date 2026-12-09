/*
 * fake.c - 게임 스레드 흉내 (./stadium --fake, 노트북에서)       담당: C
 *
 * baseball의 게임 스레드가 하는 일 중 화면에 닿는 부분만 따라 한다:
 * sim.c로 진짜 타구를 만들어 screen_hit/miss로 넣고, screen_wait_anim으로 재생 끝을 기다린다.
 * 동작하면 우편함(app/screen.c) 양쪽이 맞는다는 확인도 된다. 드라이버·Pi가 필요 없다.
 */
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>
#include "stadium.h"

static void *fake_game(void *arg)
{
	static struct hit h;
	static const long errs[] = { 0, -60, 40, -150, 120, 15, -170 };
	uint32_t seq = 0;

	(void)arg;
	for (int i = 0; !screen_quit_requested(); i++) {
		long e = errs[i % 7];
		unsigned clicks = (i % 2) ? 5 : 2;
		int batter = (i / 3) % 2;	/* 세 타석마다 YOU ↔ AI */

		screen_ready(++seq, batter);
		sleep(1);
		sim_swing(PITCH_FAST, e, clicks, (unsigned)i + 1, &h);
		printf("seq=%u err=%ld clicks=%u -> r=%d dist=%.1fm\n", seq, e, clicks, h.r, h.dist_m);
		if (h.r == R_WHIFF || h.r == R_FOUL) {
			screen_miss(seq, batter, (enum result)h.r);
		} else {
			screen_hit(seq, batter, PITCH_FAST, e, clicks, &h);
			screen_wait_anim(seq, 500);
		}
		sleep(1);
	}
	return NULL;
}

void fake_start(void)
{
	pthread_t th;

	if (pthread_create(&th, NULL, fake_game, NULL) == 0)
		pthread_detach(th);
}
