/*
 * test_game.c - game.c 규칙 테스트 (노트북에서 실행 가능)      담당: B
 *
 *   cd app && make test
 *
 * 판정·진루를 구현하기 전에는 실패가 나오는 게 정상이다.
 * 사례를 계속 추가하면서 전부 통과하게 만든다.
 */
#include <stdio.h>
#include "game.h"

static int fails, total;

#define CHECK(cond, msg) do { \
	total++; \
	if (!(cond)) { fails++; printf("FAIL: %s\n", msg); } \
} while (0)

static void test_judge(void)
{
	CHECK(judge(PITCH_FAST, 0, 5) == R_HOMER, "오차 0, 풀스윙 → 홈런");
	CHECK(judge(PITCH_FAST, -20, 2) == R_DOUBLE, "오차 -20, 컨택 → 2루타");
	CHECK(judge(PITCH_FAST, 70, 1) == R_SINGLE, "오차 70, 컨택 → 안타");
	CHECK(judge(PITCH_FAST, 100, 4) == R_OUT_FLY, "오차 100, 풀스윙 → 뜬공");
	CHECK(judge(PITCH_FAST, 150, 1) == R_OUT_GROUND, "오차 150, 컨택 → 땅볼");
	CHECK(judge(PITCH_CURVE, -250, 1) == R_WHIFF, "오차 -250 → 헛스윙");
}

static void test_runs(void)
{
	struct game g;

	game_init(&g, 1);
	g.bases = 7;	/* 만루 */
	apply(&g, R_HOMER);
	CHECK(g.score[0] == 4 && g.bases == 0, "만루 홈런 → 4점, 주자 없음");

	game_init(&g, 1);
	g.bases = 4;	/* 3루 */
	apply(&g, R_SINGLE);
	CHECK(g.score[0] == 1 && g.bases == 1, "3루 주자 + 안타 → 1점, 1루");

	game_init(&g, 1);
	g.bases = 1;	/* 1루 */
	apply(&g, R_DOUBLE);
	CHECK(g.score[0] == 0 && g.bases == 6, "1루 주자 + 2루타 → 2·3루");
}

static void test_count(void)
{
	struct game g;

	game_init(&g, 1);
	apply(&g, R_WHIFF);
	apply(&g, R_LOOKING);
	apply(&g, R_EARLY);
	CHECK(g.outs == 1 && g.strikes == 0, "스트라이크 3개 → 1아웃, 카운트 초기화");

	game_init(&g, 1);
	apply(&g, R_OUT_FLY);
	apply(&g, R_OUT_FLY);
	CHECK(apply(&g, R_OUT_FLY) == FLOW_CHANGE && g.half == 1, "3아웃 → 공수 교대");
}

int main(void)
{
	test_judge();
	test_runs();
	test_count();
	printf("%d/%d passed\n", total - fails, total);
	return fails ? 1 : 0;
}
