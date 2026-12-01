/*
 * game.c - 게임 규칙                                        담당: B
 *
 * 판정표 (오차 절댓값 기준, 시작값. 2차 면담 전 test_timing 결과로 조정)
 *
 *   오차         컨택(1~3칸)   풀스윙(4칸 이상)
 *   0~30ms       2루타         홈런
 *   30~50ms      2루타         3루타
 *   50~60ms      안타          3루타
 *   60~90ms      안타          2루타
 *   90~120ms     안타          아웃(뜬공)
 *   120~200ms    아웃(땅볼)    아웃(뜬공)
 *   200ms 초과   헛스윙        헛스윙
 */
#include <string.h>
#include "game.h"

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

enum result judge(enum pitch p, long err_ms, unsigned clicks)
{
	(void)p;
	(void)err_ms;
	(void)clicks;
	/* TODO(B): 위 판정표대로 */
	return R_WHIFF;
}

enum flow apply(struct game *g, enum result r)
{
	(void)r;
	g->last_runs = 0;
	/*
	 * TODO(B):
	 *  - 스트라이크류(R_LOOKING, R_EARLY, R_WHIFF): strikes++, 3이면 아웃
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
	case R_OUT_GROUND:	return "GRD OUT";
	case R_OUT_FLY:		return "FLY OUT";
	case R_SINGLE:		return "1B HIT";
	case R_DOUBLE:		return "2B HIT";
	case R_TRIPLE:		return "3B HIT";
	case R_HOMER:		return "HOMERUN!";
	}
	return "?";
}
