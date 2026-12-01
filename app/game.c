/*
 * game.c - 게임 규칙                                        담당: B
 *
 * 확장판: 판정은 sim.c(물리 엔진)가 하고, 여기는 카운트·진루·점수만 맡는다.
 * 하드웨어를 모르므로 노트북에서 make test 로 확인한다.
 */
#include <string.h>
#include "game.h"
#include "sim.h"

void game_init(struct game *g, int innings)
{
	memset(g, 0, sizeof(*g));
	g->innings = innings > 0 ? innings : 1;
	g->inning = 1;
}

int sweet_spot_ms(enum pitch p)
{
	return p == PITCH_CURVE ? SWEET_CURVE_MS : SWEET_FAST_MS;
}

enum result judge(enum pitch p, long err_ms, unsigned clicks, unsigned seed, struct hit *out)
{
	sim_swing(p, err_ms, clicks, seed, out);
	return (enum result)out->r;
}

enum flow apply(struct game *g, enum result r)
{
	(void)r;
	g->last_runs = 0;
	/*
	 * TODO(B):
	 *  - 스트라이크류(R_LOOKING, R_EARLY, R_WHIFF): strikes++, 3이면 아웃
	 *  - 파울(R_FOUL): strikes < 2 이면 strikes++, 아니면 그대로 (파울로는 삼진 없음)
	 *  - 아웃: outs++, 타석 종료
	 *  - n루타: b = (bases << n) | (1 << (n - 1));
	 *           득점 = b에서 bit3 이상 비트 수, bases = b & 7
	 *  - 홈런: 득점 = 주자 수 + 1, bases = 0
	 *  - 타석이 끝나면 strikes = 0
	 *  - outs == 3 이면 교대(half, inning 갱신, bases·outs 초기화)
	 *  - 마지막 이닝 말이 끝나면 FLOW_GAME_OVER
	 */
	return FLOW_CONTINUE;
}

const char *result_text(enum result r)
{
	switch (r) {
	case R_LOOKING:		return "LOOKING";
	case R_EARLY:		return "EARLY";
	case R_WHIFF:		return "STRIKE";
	case R_FOUL:		return "FOUL";
	case R_OUT_GROUND:	return "GRD OUT";
	case R_OUT_FLY:		return "FLY OUT";
	case R_SINGLE:		return "1B HIT";
	case R_DOUBLE:		return "2B HIT";
	case R_TRIPLE:		return "3B HIT";
	case R_HOMER:		return "HOMERUN!";
	}
	return "?";
}
