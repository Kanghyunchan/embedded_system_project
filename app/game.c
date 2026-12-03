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

static int count_bits(unsigned x)
{
	int n = 0;

	while (x) {
		n += (int)(x & 1u);
		x >>= 1;
	}
	return n;
}

static void advance_hit(struct game *g, int n)
{
	unsigned b = (g->bases << n) | (1u << (n - 1));
	int runs = count_bits(b >> 3);

	g->bases = b & 7u;
	g->score[g->half] += runs;
	g->last_runs = runs;
	g->strikes = 0;
}

enum flow apply(struct game *g, enum result r)
{
	g->last_runs = 0;

	switch (r) {
	case R_LOOKING:
	case R_EARLY:
	case R_WHIFF:
		if (++g->strikes < 3)
			return FLOW_CONTINUE;
		g->strikes = 0;
		g->outs++;
		break;
	case R_FOUL:
		if (g->strikes < 2)
			g->strikes++;
		return FLOW_CONTINUE;
	case R_OUT_GROUND:
	case R_OUT_FLY:
		g->strikes = 0;
		g->outs++;
		break;
	case R_SINGLE:
		advance_hit(g, 1);
		return FLOW_CONTINUE;
	case R_DOUBLE:
		advance_hit(g, 2);
		return FLOW_CONTINUE;
	case R_TRIPLE:
		advance_hit(g, 3);
		return FLOW_CONTINUE;
	case R_HOMER: {
		int runs = count_bits(g->bases & 7u) + 1;

		g->bases = 0;
		g->score[g->half] += runs;
		g->last_runs = runs;
		g->strikes = 0;
		return FLOW_CONTINUE;
	}
	}

	if (g->outs >= 3) {
		g->outs = 0;
		g->bases = 0;
		g->strikes = 0;
		if (g->half == 0) {
			g->half = 1;
			return FLOW_CHANGE;
		}
		if (g->inning >= g->innings)
			return FLOW_GAME_OVER;
		g->half = 0;
		g->inning++;
		return FLOW_CHANGE;
	}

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
