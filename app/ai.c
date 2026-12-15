/*
 * ai.c - 컴퓨터 상대                                         담당: B
 *
 * 타자 AI 한 번의 스윙
 *   1. 칠지 말지: 이 게임에는 볼이 없어서 안 치면 무조건 스트라이크다. 그래서 거의 친다.
 *   2. 구종 예측: 맞히면 그 공의 스윗스팟을 노리고, 틀리면 다른 공의 스윗스팟을 노린다.
 *      노린 시각 = sweet(예측), 실제 기준 = sweet(실제) → 오차에 ±200ms가 더해진다.
 *   3. 타이밍 잡음: 정규분포 N(0, σ). σ가 난이도다 (EASY 170ms, HARD 75ms).
 *      정규분포는 Box-Muller 변환으로 균등분포 두 개에서 만든다.
 *   4. 스윙 크기(클릭 수): 5~8 (EASY) / 5~10 (HARD). 8 이상이면 풀스윙 (game.h).
 *
 * 숫자는 make ai 결과(난이도별 타율)를 보고 맞춘다.
 *   sim.c는 오차 200ms 안이면 대부분 맞히고 단타가 많아서, σ를 키워도 타율이 0.35 아래로 잘 안 내려간다.
 *   타율을 더 낮추려면 여기보다 sim.h의 단타·아웃 경계를 손보는 게 맞다 (사람 타자도 같이 바뀐다).
 *   기준은 사람이 실제로 친 기록: ./baseball -v 로그의 결과를 세어 make ai 표와 비교한다.
 */
#include <math.h>
#include <stdlib.h>

#include "ai.h"

struct ai_param {
	int take_pct;		/* 안 칠 확률 (%), 2스트라이크면 절반 */
	int read_pct;		/* 구종 예측이 맞을 확률 (%) */
	float sigma_ms;		/* 타이밍 잡음 표준편차 */
	unsigned clicks_min, clicks_max;
	int curve_pct;		/* 투수 AI: 변화구 비율 (%) */
};

static const struct ai_param P[] = {
	[AI_EASY] = { .take_pct = 12, .read_pct = 40, .sigma_ms = 170.0f,
		      .clicks_min = 5, .clicks_max = 8, .curve_pct = 35 },
	[AI_HARD] = { .take_pct = 4, .read_pct = 65, .sigma_ms = 75.0f,
		      .clicks_min = 5, .clicks_max = 10, .curve_pct = 52 },
};

static float uni(struct ai *ai)		/* (0, 1] */
{
	return ((float)rand_r(&ai->rng) + 1.0f) / ((float)RAND_MAX + 1.0f);
}

static int pct(struct ai *ai, int p)
{
	return (int)(rand_r(&ai->rng) % 100) < p;
}

/* Box-Muller: U1, U2 ~ 균등(0,1] → sqrt(-2 ln U1) * cos(2π U2) ~ N(0, 1) */
static float gauss(struct ai *ai)
{
	float u1 = uni(ai), u2 = uni(ai);

	return sqrtf(-2.0f * logf(u1)) * cosf(2.0f * 3.14159265f * u2);
}

void ai_init(struct ai *ai, enum ai_level level, unsigned seed)
{
	ai->level = level;
	ai->rng = seed ? seed : 1;
	ai->last[0] = ai->last[1] = 0;
}

enum pitch ai_choose_pitch(struct ai *ai, const struct game *g)
{
	const struct ai_param *p = &P[ai->level];
	int curve = p->curve_pct;
	enum pitch pick;

	if (g->strikes == 2)
		curve += 15;		/* 결정구는 변화구를 더 자주 */
	pick = pct(ai, curve) ? PITCH_CURVE : PITCH_FAST;

	/* HARD: 같은 공을 세 번 연속 던지지 않는다 (사람이 패턴을 못 읽게) */
	if (ai->level == AI_HARD && ai->last[0] == pick && ai->last[1] == pick)
		pick = (pick == PITCH_FAST) ? PITCH_CURVE : PITCH_FAST;
	ai->last[1] = ai->last[0];
	ai->last[0] = pick;
	return pick;
}

int ai_swing(struct ai *ai, enum pitch p, const struct game *g, long *err_ms, unsigned *clicks)
{
	const struct ai_param *q = &P[ai->level];
	int take = q->take_pct;
	enum pitch guess;
	float e;

	if (g->strikes == 2)
		take /= 2;		/* 2스트라이크면 거의 무조건 친다 */
	if (pct(ai, take))
		return 0;

	guess = pct(ai, q->read_pct) ? p : (p == PITCH_FAST ? PITCH_CURVE : PITCH_FAST);
	e = (float)(sweet_spot_ms(guess) - sweet_spot_ms(p)) + q->sigma_ms * gauss(ai);

	*err_ms = lroundf(e);
	*clicks = q->clicks_min + (unsigned)rand_r(&ai->rng) % (q->clicks_max - q->clicks_min + 1);
	return 1;
}

const char *ai_level_name(enum ai_level l)
{
	return l == AI_HARD ? "HARD" : "EASY";
}
