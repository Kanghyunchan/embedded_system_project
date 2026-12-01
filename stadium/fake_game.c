/*
 * fake_game.c - baseball 대신 타구를 보내는 개발 도구 (노트북에서)
 *
 *   터미널 1: ./stadium
 *   터미널 2: make fake && ./fake_game
 *
 * A의 link.c와 B의 sim.c를 그대로 쓴다. 둘이 완성돼야 동작하고,
 * 동작하면 소켓 프로토콜(bb_stadium.h) 양쪽이 맞는다는 확인도 된다.
 * 드라이버·Pi가 필요 없다.
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "link.h"

int main(void)
{
	static struct hit h;
	static const long errs[] = { 0, -60, 40, -150, 120, 15, -170 };
	uint32_t seq = 0;

	link_init();
	for (int i = 0;; i++) {
		long e = errs[i % 7];
		unsigned clicks = (i % 2) ? 5 : 2;

		link_try_connect();
		if (!link_connected()) {
			fprintf(stderr, "stadium 없음, 1초 뒤 다시\n");
			sleep(1);
			continue;
		}
		link_ready(++seq);
		sleep(1);
		sim_swing(PITCH_FAST, e, clicks, (unsigned)i + 1, &h);
		printf("seq=%u err=%ld clicks=%u -> r=%d dist=%.1fm\n", seq, e, clicks, h.r, h.dist_m);
		if (h.r == R_WHIFF || h.r == R_FOUL)
			link_miss(seq, (enum result)h.r);
		else {
			link_hit(seq, PITCH_FAST, e, clicks, &h);
			link_wait_anim(seq, 500);
		}
		sleep(1);
	}
}
