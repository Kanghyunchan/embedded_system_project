/*
 * main.c - 응용 프로그램 baseball (상태머신)                 담당: C
 *
 *   IDLE → WAIT_PITCH → DELAY → WAIT_SWING → RESULT → (WAIT_PITCH | CHANGE | GAME_OVER)
 *
 * 실행: sudo ./baseball [-i 이닝수] [-v]
 *   -v : 매 투구 t0·t1·오차·클릭 수를 터미널에 출력 (판정표 조정용 로그)
 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "game.h"
#include "hw.h"
#include "display.h"

enum state { S_IDLE, S_WAIT_PITCH, S_DELAY, S_WAIT_SWING, S_RESULT, S_CHANGE, S_GAME_OVER };

static int verbose;

static void sleep_ms(int ms)
{
	usleep((useconds_t)ms * 1000);
}

int main(int argc, char **argv)
{
	struct game g;
	enum state st = S_IDLE;
	enum pitch pitch = PITCH_FAST;
	enum result res = R_LOOKING;
	enum flow flow = FLOW_CONTINUE;
	long err_ms = 0;
	uint64_t t0 = 0;
	int innings = 1;
	int opt;

	while ((opt = getopt(argc, argv, "i:v")) != -1) {
		switch (opt) {
		case 'i': innings = atoi(optarg); break;
		case 'v': verbose = 1; break;
		default:
			fprintf(stderr, "usage: %s [-i innings] [-v]\n", argv[0]);
			return 1;
		}
	}

	if (hw_open_all() < 0)
		return 1;
	srand((unsigned)time(NULL));

	for (;;) {
		switch (st) {
		case S_IDLE:
			show_idle();
			hw_button_flush();
			if (hw_button_read() < 0)
				goto out;
			game_init(&g, innings);
			st = S_WAIT_PITCH;
			break;

		case S_WAIT_PITCH: {
			int b;

			show_state(&g, g.half ? "P1 PITCHING" : "P2 PITCHING");
			hw_button_flush();
			b = hw_button_read();
			if (b < 0)
				goto out;
			pitch = (b == BB_BTN_CURVE) ? PITCH_CURVE : PITCH_FAST;
			hw_encoder_flush();	/* 투구 전에 돌려둔 펄스 버리기 */
			st = S_DELAY;
			break;
		}

		case S_DELAY:
			sleep_ms(500 + rand() % 1501);	/* 랜덤 지연 0.5~2.0초 */
			hw_buzzer_play(BB_BUZ_PITCH);
			t0 = hw_buzzer_t0();
			st = S_WAIT_SWING;
			break;

		case S_WAIT_SWING: {
			struct enc_swing s;
			int r = hw_encoder_wait(SWING_TIMEOUT_MS + ENC_WINDOW_MS, &s);

			err_ms = 0;
			if (r < 0)
				goto out;
			if (r == 0) {
				res = R_LOOKING;
			} else if (s.t_first_ns < t0) {
				res = R_EARLY;
			} else {
				long dt_ms = (long)((s.t_first_ns - t0) / 1000000);

				err_ms = dt_ms - sweet_spot_ms(pitch);
				res = judge(pitch, err_ms, s.clicks);
			}
			if (verbose)
				printf("pitch=%d t0=%llu t1=%llu err=%ldms clicks=%u -> %s\n",
				       pitch, (unsigned long long)t0,
				       r > 0 ? (unsigned long long)s.t_first_ns : 0ULL,
				       err_ms, r > 0 ? s.clicks : 0, result_text(res));
			st = S_RESULT;
			break;
		}

		case S_RESULT:
			flow = apply(&g, res);
			show_result(&g, res, err_ms, pitch);
			sleep_ms(1500);
			st = flow == FLOW_GAME_OVER ? S_GAME_OVER :
			     flow == FLOW_CHANGE ? S_CHANGE : S_WAIT_PITCH;
			break;

		case S_CHANGE:
			show_state(&g, "CHANGE!");
			hw_buzzer_play(BB_BUZ_CHANGE);
			sleep_ms(2000);
			st = S_WAIT_PITCH;
			break;

		case S_GAME_OVER:
			show_game_over(&g);
			hw_button_flush();
			if (hw_button_read() < 0)
				goto out;
			st = S_IDLE;
			break;
		}
	}

out:
	hw_close_all();
	return 1;
}
