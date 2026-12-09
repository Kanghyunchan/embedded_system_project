/*
 * test_ai.c - AI 타자 밸런스 표 + 기본 검사 (노트북에서 실행)   담당: B
 *
 *   cd app && make ai
 *
 * 1. 난이도별로 AI 타자 N타석을 시뮬레이션해서 투구별 결과 분포와 타석 단위 타율을 출력한다.
 *    사람이 직구·변화구를 반반 섞어 던진다고 가정한다.
 * 2. 원칙 검사: AI도 같은 judge()를 거친다, HARD가 EASY보다 잘 친다, 같은 seed면 같은 결과.
 */
#include <stdio.h>
#include <stdlib.h>
#include "ai.h"
#include "game.h"
#include "sim.h"

#define N	3000

static int fails, total;
static struct hit h;

#define CHECK(cond, msg) do { \
	total++; \
	if (!(cond)) { fails++; printf("FAIL: %s\n", msg); } \
} while (0)

struct tally {
	int n[R_HOMER + 1];	/* 투구별 결과 */
	int pitches, swings;
	int pa, hits, hr, k;	/* 타석 단위 */
};

/* 한 투구 */
static enum result one(struct ai *ai, struct game *g, enum pitch p, unsigned seed, struct tally *t)
{
	long err = 0;
	unsigned clicks = 0;
	enum result r;

	if (!ai_swing(ai, p, g, &err, &clicks) || err > SWING_TIMEOUT_MS - sweet_spot_ms(p)) {
		r = R_LOOKING;		/* 안 쳤거나, 너무 늦어서 게임에서는 타임아웃 */
	} else {
		t->swings++;
		r = judge(p, err, clicks, seed, &h);
	}
	t->n[r]++;
	t->pitches++;
	return r;
}

/* N타석: 3스트라이크 또는 인플레이까지. 사람이 직구·변화구를 무작위로 반반 던진다고 가정 */
static void run(enum ai_level lv, unsigned seed, struct tally *t)
{
	struct ai ai;
	struct game g;
	unsigned s = seed;

	ai_init(&ai, lv, seed);
	game_init(&g, 1);
	for (int i = 0; i < N; i++) {
		g.strikes = 0;
		for (;;) {
			enum pitch p = (rand_r(&s) & 1) ? PITCH_CURVE : PITCH_FAST;
			enum result r = one(&ai, &g, p, rand_r(&s), t);

			if (r == R_FOUL) {
				if (g.strikes < 2)
					g.strikes++;
				continue;
			}
			if (r <= R_WHIFF) {
				if (++g.strikes < 3)
					continue;
				t->k++;
				break;
			}
			if (r >= R_SINGLE)
				t->hits++;
			if (r == R_HOMER)
				t->hr++;
			break;
		}
		t->pa++;
	}
}

static void print(enum ai_level lv, const struct tally *t)
{
	static const char *name[] = { "루킹", "이른", "헛", "파울", "땅아웃", "뜬아웃",
				      "1B", "2B", "3B", "HR" };

	printf("[%s] %d타석, 투구 %d, 스윙 %d\n  투구별: ", ai_level_name(lv), t->pa, t->pitches, t->swings);
	for (int r = 0; r <= R_HOMER; r++)
		printf("%s %.1f%%  ", name[r], 100.0 * t->n[r] / t->pitches);
	printf("\n  타율 %.3f  삼진율 %.1f%%  홈런/타석 %.1f%%\n\n",
	       (double)t->hits / t->pa, 100.0 * t->k / t->pa, 100.0 * t->hr / t->pa);
}

int main(void)
{
	struct tally e = { 0 }, hd = { 0 }, e2 = { 0 };
	struct ai a, b;
	struct game g;

	run(AI_EASY, 7, &e);
	run(AI_HARD, 7, &hd);
	print(AI_EASY, &e);
	print(AI_HARD, &hd);

	CHECK(hd.hits > e.hits, "HARD가 EASY보다 안타가 많아야 한다");
	CHECK(e.swings > e.pitches * 80 / 100, "볼이 없는 게임이라 AI는 80% 이상 쳐야 한다");

	run(AI_EASY, 7, &e2);
	CHECK(e2.hits == e.hits && e2.swings == e.swings, "같은 seed면 같은 결과 (rand_r 상태가 분리돼 있음)");

	/* 투수 AI: HARD는 같은 공을 세 번 연속 던지지 않는다 */
	ai_init(&a, AI_HARD, 3);
	game_init(&g, 1);
	{
		enum pitch p0 = 0, p1 = 0;
		int ok = 1, curves = 0;

		for (int i = 0; i < 1000; i++) {
			enum pitch p = ai_choose_pitch(&a, &g);

			if (i >= 2 && p == p0 && p == p1)
				ok = 0;
			curves += p == PITCH_CURVE;
			p1 = p0;
			p0 = p;
		}
		CHECK(ok, "HARD 투수는 같은 구종 3연속 없음");
		CHECK(curves > 300 && curves < 700, "변화구 비율 30~70%");
		printf("HARD 투수 변화구 비율 %.1f%%\n", curves / 10.0);
	}
	ai_init(&b, AI_EASY, 3);
	{
		int curves = 0;

		for (int i = 0; i < 1000; i++)
			curves += ai_choose_pitch(&b, &g) == PITCH_CURVE;
		printf("EASY 투수 변화구 비율 %.1f%%\n", curves / 10.0);
	}

	printf("\n%d/%d 통과\n", total - fails, total);
	return fails ? 1 : 0;
}
