/*
 * main.c - 응용 프로그램 baseball (상태머신)                 담당: A (통합)
 *
 *   IDLE → WAIT_PITCH → DELAY → WAIT_SWING → RESULT → (WAIT_PITCH | CHANGE | GAME_OVER)
 *
 * 실행: ./scripts/run.sh            (코어 고정해서 stadium과 같이)
 *       taskset -c 1 ./baseball [-i 이닝수] [-v]
 *   -v : 매 투구 t0·t1·오차·클릭 수·타구 값을 터미널에 출력 (밸런스 조정용 로그)
 *
 * 하드웨어에 닿는 프로그램은 이것 하나다 (드라이버 5개 모두 사용).
 * 렌더러(stadium)는 link.c로 선택 연결한다. 없어도 게임은 똑같이 돈다.
 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "game.h"
#include "sim.h"
#include "hw.h"
#include "display.h"
#include "link.h"

enum state { S_IDLE, S_WAIT_PITCH, S_DELAY, S_WAIT_SWING, S_RESULT, S_CHANGE, S_GAME_OVER };

static int verbose;
static struct hit hit;		/* 마지막 타구 (약 13KB라 스택 대신 static) */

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
	uint32_t seq = 0;		/* 타석(투구) 번호, 렌더러 메시지에 붙는다 */
	unsigned last_clicks = 0;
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
	link_init();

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
			link_try_connect();	/* 렌더러를 나중에 켜도 여기서 붙는다 */
			link_ready(++seq);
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
			hit.r = -1;		/* -1 = 타구 없음 */
			if (r < 0)
				goto out;
			if (r == 0) {
				res = R_LOOKING;
			} else if (s.t_first_ns < t0) {
				res = R_EARLY;
			} else {
				long dt_ms = (long)((s.t_first_ns - t0) / 1000000);

				err_ms = dt_ms - sweet_spot_ms(pitch);
				last_clicks = s.clicks;
				res = judge(pitch, err_ms, s.clicks, (unsigned)(t0 ^ seq), &hit);
			}
			if (verbose) {
				printf("pitch=%d t0=%llu t1=%llu err=%ldms clicks=%u -> %s",
				       pitch, (unsigned long long)t0,
				       r > 0 ? (unsigned long long)s.t_first_ns : 0ULL,
				       err_ms, r > 0 ? s.clicks : 0, result_text(res));
				if (hit.r >= 0 && res != R_WHIFF)
					printf("  v0=%.1f theta=%.1f phi=%.1f dist=%.1fm",
					       hit.v0, hit.theta_deg, hit.phi_deg, hit.dist_m);
				printf("\n");
			}
			st = S_RESULT;
			break;
		}

		case S_RESULT:
			flow = apply(&g, res);
			show_result(&g, res, err_ms, pitch);	/* LCD·LED는 바로 */
			if (res == R_HOMER || res == R_SINGLE || res == R_DOUBLE ||
			    res == R_TRIPLE || res == R_OUT_FLY || res == R_OUT_GROUND) {
				link_hit(seq, pitch, err_ms, last_clicks, &hit);
				link_wait_anim(seq, 500);	/* 렌더러 없으면 바로 돌아옴 */
			} else {
				link_miss(seq, res);
			}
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
