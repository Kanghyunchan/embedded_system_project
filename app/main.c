/*
 * main.c - 응용 프로그램 baseball (상태머신 + 스레드 구성)     담당: A (통합)
 *
 *   IDLE(난이도) → WAIT_PITCH → DELAY → WAIT_SWING → RESULT → (WAIT_PITCH | CHANGE | GAME_OVER)
 *
 * 1인용: 사람 vs AI, 공수 교대.
 *   초(half 0) = YOU 타격, AI 투구  → 구종은 ai_choose_pitch(), 스윙은 엔코더
 *   말(half 1) = YOU 투구, AI 타격  → 구종은 버튼,          스윙은 ai_swing()
 *   어느 쪽이든 판정은 같은 judge() → sim.c 물리 엔진.
 *
 * 한 프로세스, 스레드 셋 (코어 0은 커널: 드라이버 hrtimer)
 *   코어 1: 게임 스레드 = 이 main(). 버튼·엔코더 read()에서 잠든다.
 *   코어 2: 렌더 스레드 = stadium/render.c의 render_run(). raylib은 InitWindow를 부른 스레드에서만 그린다.
 *   코어 3: 기대 타율 스레드 (stadium/montecarlo.c)
 *   둘 사이는 screen.c 우편함 (mutex + condvar). 예전의 소켓(link.c ↔ net.c)을 대신한다.
 *
 * 실행: ./baseball [-i 이닝수] [-v] [-n]
 *   -v : 매 투구 t0·t1·오차·클릭 수·타구 값을 터미널에 출력 (밸런스 조정용 로그)
 *   -n : 화면 없이 (LCD·LED만). SCREEN=0으로 빌드하면 항상 화면 없음.
 * 종료: 화면에서 ESC, 또는 터미널에서 Ctrl+C
 */
#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "game.h"
#include "sim.h"
#include "ai.h"
#include "hw.h"
#include "display.h"
#include "screen.h"
#ifndef NO_SCREEN
#include "render.h"
#endif

enum state { S_IDLE, S_WAIT_PITCH, S_DELAY, S_WAIT_SWING, S_RESULT, S_CHANGE, S_GAME_OVER };

#define YOU_BAT	0	/* game.half */
#define AI_BAT	1

static int verbose;
static struct hit hit;		/* 마지막 타구 (약 13KB라 스택 대신 static) */
static volatile sig_atomic_t got_signal;
static pthread_t game_tid;

static void sleep_ms(int ms)
{
	if (ms > 0)
		usleep((useconds_t)ms * 1000);
}

static void on_signal(int sig)
{
	(void)sig;
	got_signal = 1;		/* 시그널 핸들러에서는 플래그만 (mutex는 async-signal-safe가 아님) */
}

static int quitting(void)
{
	return got_signal || screen_quit_requested();
}

/* 지금 스레드를 코어 하나에 고정. 노트북 등에서 실패해도 게임은 돈다 */
static void pin_self(int cpu)
{
	cpu_set_t set;

	CPU_ZERO(&set);
	CPU_SET(cpu, &set);
	if (pthread_setaffinity_np(pthread_self(), sizeof(set), &set) != 0)
		fprintf(stderr, "baseball: core %d pin failed (ignored)\n", cpu);
}

#ifndef NO_SCREEN
static void *render_thread(void *arg)
{
	(void)arg;
	pin_self(2);
	render_run(0, -1, NULL);	/* ESC로 창이 닫히면 돌아온다 */
	screen_set_enabled(0);
	screen_request_quit();
	/* 게임 스레드가 read()에서 잠들어 있으면 시그널로 깨워서(EINTR) 끝내게 한다 */
	pthread_kill(game_tid, SIGUSR1);
	return NULL;
}
#endif

static int is_ball_in_play(enum result r)
{
	return r == R_HOMER || r == R_SINGLE || r == R_DOUBLE ||
	       r == R_TRIPLE || r == R_OUT_FLY || r == R_OUT_GROUND;
}

int main(int argc, char **argv)
{
	struct game g;
	struct ai ai;
	enum state st = S_IDLE;
	enum pitch pitch = PITCH_FAST;
	enum result res = R_LOOKING;
	enum flow flow = FLOW_CONTINUE;
	long err_ms = 0;
	uint64_t t0 = 0;
	uint32_t seq = 0;		/* 타석(투구) 번호, 화면 이벤트에 붙는다 */
	unsigned last_clicks = 0;
	int innings = 1, use_screen = 1, opt;
	struct sigaction sa = { 0 };
	sigset_t block;
#ifndef NO_SCREEN
	pthread_t rtid;
#endif

	while ((opt = getopt(argc, argv, "i:vn")) != -1) {
		switch (opt) {
		case 'i': innings = atoi(optarg); break;
		case 'v': verbose = 1; break;
		case 'n': use_screen = 0; break;
		default:
			fprintf(stderr, "usage: %s [-i innings] [-v] [-n]\n", argv[0]);
			return 1;
		}
	}
#ifdef NO_SCREEN
	use_screen = 0;
#endif

	if (hw_open_all() < 0)
		return 1;
	srand((unsigned)time(NULL));
	screen_init();

	/* SA_RESTART를 주지 않는다: 시그널이 오면 read()/poll()이 EINTR로 돌아와서 끝낼 수 있다 */
	sa.sa_handler = on_signal;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGUSR1, &sa, NULL);

	game_tid = pthread_self();
	pin_self(1);

#ifndef NO_SCREEN
	if (use_screen) {
		/* 렌더 스레드는 시그널을 막은 채로 태어난다 → 시그널은 항상 게임 스레드로 간다 */
		sigemptyset(&block);
		sigaddset(&block, SIGINT);
		sigaddset(&block, SIGTERM);
		sigaddset(&block, SIGUSR1);
		pthread_sigmask(SIG_BLOCK, &block, NULL);
		screen_set_enabled(1);
		if (pthread_create(&rtid, NULL, render_thread, NULL) != 0) {
			fprintf(stderr, "baseball: render thread failed, LCD/LED only\n");
			screen_set_enabled(0);
			use_screen = 0;
		}
		pthread_sigmask(SIG_UNBLOCK, &block, NULL);
	}
#else
	(void)block;
	(void)use_screen;
#endif

	while (!quitting()) {
		switch (st) {
		case S_IDLE: {
			int b;

			show_idle();
			hw_button_flush();
			b = hw_button_read();		/* 버튼1 = EASY, 버튼2 = HARD */
			if (b < 0)
				goto out;
			ai_init(&ai, b == BB_BTN_CURVE ? AI_HARD : AI_EASY, (unsigned)time(NULL));
			game_init(&g, innings);
			if (verbose)
				printf("new game: AI %s, %d inning(s)\n", ai_level_name(ai.level), g.innings);
			st = S_WAIT_PITCH;
			break;
		}

		case S_WAIT_PITCH:
			screen_ready(++seq, g.half);
			if (g.half == YOU_BAT) {
				/* AI 투구: 구종은 결과가 나올 때까지 숨긴다 (LED CURVE는 show_result에서) */
				show_state(&g, "AI PITCHING...");
				pitch = ai_choose_pitch(&ai, &g);
				sleep_ms(800);
			} else {
				int b;

				show_state(&g, "B1 FAST B2 CURVE");
				hw_button_flush();
				b = hw_button_read();
				if (b < 0)
					goto out;
				pitch = (b == BB_BTN_CURVE) ? PITCH_CURVE : PITCH_FAST;
			}
			hw_encoder_flush();	/* 투구 전에 돌려둔 펄스 버리기 */
			st = S_DELAY;
			break;

		case S_DELAY:
			sleep_ms(500 + rand() % 1501);	/* 랜덤 지연 0.5~2.0초 */
			hw_buzzer_play(BB_BUZ_PITCH);
			t0 = hw_buzzer_t0();
			st = S_WAIT_SWING;
			break;

		case S_WAIT_SWING:
			err_ms = 0;
			last_clicks = 0;
			hit.r = -1;		/* -1 = 타구 없음 */

			if (g.half == YOU_BAT) {
				/* 사람 타격: 엔코더 */
				struct enc_swing s;
				int r = hw_encoder_wait(SWING_TIMEOUT_MS + ENC_WINDOW_MS, &s);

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
			} else {
				/* AI 타격: 사람과 같은 입력(오차·클릭)을 만들고 같은 judge()로 */
				long when;

				if (!ai_swing(&ai, pitch, &g, &err_ms, &last_clicks)) {
					sleep_ms(SWING_TIMEOUT_MS);
					res = R_LOOKING;
				} else if ((when = sweet_spot_ms(pitch) + err_ms) > SWING_TIMEOUT_MS) {
					sleep_ms(SWING_TIMEOUT_MS);
					res = R_LOOKING;	/* 너무 늦음 = 사람의 타임아웃과 같다 */
				} else if (when < 0) {
					res = R_EARLY;
				} else {
					sleep_ms((int)when);	/* 실제로 그 시각에 휘두르는 것처럼 */
					res = judge(pitch, err_ms, last_clicks, (unsigned)(t0 ^ seq), &hit);
				}
			}

			if (verbose) {
				printf("%s pitch=%d err=%ldms clicks=%u -> %s",
				       g.half == YOU_BAT ? "YOU bat" : "AI  bat",
				       pitch, err_ms, last_clicks, result_text(res));
				if (hit.r >= 0 && res != R_WHIFF)
					printf("  v0=%.1f theta=%.1f phi=%.1f dist=%.1fm",
					       hit.v0, hit.theta_deg, hit.phi_deg, hit.dist_m);
				printf("\n");
			}
			st = S_RESULT;
			break;

		case S_RESULT: {
			int batter = g.half;	/* apply()가 공수 교대로 half를 바꾸기 전에 */

			flow = apply(&g, res);
			show_result(&g, res, err_ms, pitch);	/* LCD·LED는 바로 */
			if (is_ball_in_play(res)) {
				screen_hit(seq, batter, pitch, err_ms, last_clicks, &hit);
				screen_wait_anim(seq, 500);	/* 화면 없으면 바로 돌아옴 */
			} else {
				screen_miss(seq, batter, res);
			}
			sleep_ms(1500);
			st = flow == FLOW_GAME_OVER ? S_GAME_OVER :
			     flow == FLOW_CHANGE ? S_CHANGE : S_WAIT_PITCH;
			break;
		}

		case S_CHANGE:
			show_state(&g, g.half == YOU_BAT ? "CHANGE! YOU BAT" : "CHANGE! YOU PIT");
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
	screen_request_quit();
#ifndef NO_SCREEN
	if (use_screen)
		pthread_join(rtid, NULL);
#endif
	hw_led(0);
	hw_lcd("BYE", "");
	hw_close_all();
	return 0;
}
