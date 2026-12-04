/*
 * test_game.c - game.c 규칙 테스트 (노트북에서 실행 가능)      담당: B
 *
 *   cd app && make test
 *
 * 확장판: 판정(어떤 타구가 되는지)은 test_sim.c가, 여기는 카운트·진루·점수만 본다.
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

static void test_foul(void)
{
	struct game g;

	game_init(&g, 1);
	apply(&g, R_FOUL);
	apply(&g, R_FOUL);
	CHECK(g.strikes == 2 && g.outs == 0, "파울 2개 → 2스트라이크");
	apply(&g, R_FOUL);
	CHECK(g.strikes == 2 && g.outs == 0, "2스트라이크 뒤 파울 → 카운트 유지");
	apply(&g, R_WHIFF);
	CHECK(g.outs == 1 && g.strikes == 0, "그다음 헛스윙 → 삼진");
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

	game_init(&g, 1);
	g.bases = 7;	/* 만루 */
	g.strikes = 2;
	apply(&g, R_TRIPLE);
	CHECK(g.score[0] == 3 && g.last_runs == 3 && g.bases == 4 && g.strikes == 0,
	      "만루 3루타 → 3점, 3루만 남고 스트라이크 초기화");

	game_init(&g, 1);
	g.bases = 7;	/* 만루 */
	apply(&g, R_DOUBLE);
	CHECK(g.score[0] == 2 && g.last_runs == 2 && g.bases == 6,
	      "만루 2루타 → 2점, 2·3루");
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
	g.bases = 5;
	apply(&g, R_OUT_FLY);
	apply(&g, R_OUT_FLY);
	CHECK(apply(&g, R_OUT_FLY) == FLOW_CHANGE && g.half == 1 && g.outs == 0 && g.bases == 0,
	      "3아웃 → 공수 교대 및 아웃·주자 초기화");

	/* 1이닝 말 3아웃 → 게임 종료 */
	apply(&g, R_OUT_GROUND);
	apply(&g, R_OUT_GROUND);
	CHECK(apply(&g, R_OUT_GROUND) == FLOW_GAME_OVER, "마지막 이닝 말 3아웃 → 게임 종료");

	/* 다중 이닝(2이닝): 1회 말 3아웃 → 2회 초 */
	game_init(&g, 2);
	g.half = 1;
	apply(&g, R_SINGLE);
	CHECK(g.score[1] == 0 && g.bases == 1, "말 공격 안타 → 1루");
	apply(&g, R_HOMER);
	CHECK(g.score[1] == 2 && g.last_runs == 2 && g.bases == 0, "말 공격 2점 홈런 → HOME 득점");
	apply(&g, R_OUT_FLY);
	apply(&g, R_OUT_FLY);
	CHECK(apply(&g, R_OUT_FLY) == FLOW_CHANGE && g.inning == 2 && g.half == 0,
	      "2이닝 경기 1회 말 3아웃 → 2회 초");
}

int main(void)
{
	test_foul();
	test_runs();
	test_count();
	printf("%d/%d passed\n", total - fails, total);
	return fails ? 1 : 0;
}
