/*
 * test_sim.c - 물리 엔진 결과 표 + 기본 검사 (노트북에서 실행)   담당: B
 *
 *   cd app && make sim
 *
 * 1. 오차(-200~+200ms) × 스윙 종류 × 구종별 결과 표 → 밸런스를 눈으로 본다
 *    (홈런만 나오거나 아웃만 나오면 sim.h 상수를 조정)
 * 2. 설계 문서의 약속을 검사한다. sim.c를 다 채우기 전에는 실패가 정상이다.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "game.h"
#include "sim.h"

static int fails, total;
static struct hit h;

#define CHECK(cond, msg) do { \
	total++; \
	if (!(cond)) { fails++; printf("FAIL: %s\n", msg); } \
} while (0)

static const char *short_name(int r)
{
	switch (r) {
	case R_WHIFF:		return "헛";
	case R_FOUL:		return "파";
	case R_OUT_GROUND:	return "땅";
	case R_OUT_FLY:		return "뜬";
	case R_SINGLE:		return "1B";
	case R_DOUBLE:		return "2B";
	case R_TRIPLE:		return "3B";
	case R_HOMER:		return "HR";
	}
	return "?";
}

/* 같은 조건을 seed만 바꿔 20번 쳐서 가장 많이 나온 결과 */
static int mode_result(enum pitch p, long e, unsigned clicks)
{
	int cnt[16] = { 0 }, best = 0;

	for (unsigned s = 1; s <= 20; s++) {
		sim_swing(p, e, clicks, s, &h);
		if (h.r >= 0 && h.r < 16)
			cnt[h.r]++;
	}
	for (int r = 0; r < 16; r++)
		if (cnt[r] > cnt[best])
			best = r;
	return best;
}

static void print_table(void)
{
	const char *names[4] = { "직구 컨택", "직구 풀  ", "변화 컨택", "변화 풀  " };

	printf("오차(ms)   ");
	for (long e = -200; e <= 200; e += 20)
		printf("%5ld", e);
	printf("\n");
	for (int k = 0; k < 4; k++) {
		enum pitch p = k < 2 ? PITCH_FAST : PITCH_CURVE;
		unsigned c = (k % 2) ? FULL_SWING_CLICKS : 1;

		printf("%s ", names[k]);
		for (long e = -200; e <= 200; e += 20)
			printf("%5s", short_name(mode_result(p, e, c)));
		printf("\n");
	}
	printf("(헛=헛스윙 파=파울 땅=땅볼아웃 뜬=뜬공아웃, 20번 중 최빈값)\n\n");
}

static void test_rules(void)
{
	sim_swing(PITCH_FAST, 250, 5, 1, &h);
	CHECK(h.r == R_WHIFF, "오차 250ms → 헛스윙");

	sim_swing(PITCH_FAST, 0, FULL_SWING_CLICKS, 1, &h);
	CHECK(h.r == R_HOMER, "오차 0, 풀스윙 → 홈런");
	CHECK(h.v0 > 45.0f, "풀스윙 정타 속도 ≈ 48m/s");
	CHECK(h.dist_m >= sim_fence_dist(h.phi_deg) - 0.5f, "홈런이면 dist_m = 펜스 통과 지점");

	sim_swing(PITCH_FAST, -180, 1, 1, &h);
	CHECK(h.r == R_FOUL, "오차 -180 → φ ≈ 54° → 파울");

	sim_swing(PITCH_FAST, -150, 1, 1, &h);
	CHECK(h.theta_deg < SIM_GROUND_DEG, "오차 -150 컨택 → 발사각이 낮다(땅볼)");
	CHECK(h.r == R_OUT_GROUND || h.r == R_SINGLE, "낮은 타구 → 땅볼 아웃 또는 안타");

	sim_swing(PITCH_FAST, 0, FULL_SWING_CLICKS - 1, 1, &h);
	CHECK(h.v0 > 36.0f && h.v0 < 40.0f, "컨택 정타 속도 ≈ 38m/s");
	CHECK(h.dist_m < SIM_FENCE_CENTER, "컨택 스윙은 담장을 못 넘는다");

	sim_swing(PITCH_CURVE, -70, 2, 1, &h);
	CHECK(h.r == R_OUT_GROUND, "투수·포수 앞 짧은 땅볼은 1루타가 아니라 땅볼 아웃");

	sim_swing(PITCH_FAST, 30, FULL_SWING_CLICKS, 7, &h);
	CHECK(h.phi_deg < 0.0f, "늦게 치면 우측(φ < 0)");
	sim_swing(PITCH_FAST, -30, FULL_SWING_CLICKS, 7, &h);
	CHECK(h.phi_deg > 0.0f, "빨리 치면 좌측(φ > 0)");

	/* 궤적 */
	sim_swing(PITCH_FAST, 60, FULL_SWING_CLICKS, 3, &h);
	CHECK(h.n > 0 && h.n <= SIM_PATH_MAX, "궤적 점 수가 1~800");
	CHECK(h.n > 0 && fabsf(h.path[0].z - SIM_Z0) < 0.5f, "궤적은 높이 1m에서 시작");
	if (h.r != R_HOMER && h.r != R_FOUL)
		CHECK(h.fielder >= 0 && h.n > 0 && h.path[h.n - 1].t <= h.catch_t + 0.011f,
		      "인플레이 타구는 수비수가 있고, 궤적은 catch_t까지만");

	/* 재현성 */
	{
		struct hit a;

		sim_swing(PITCH_CURVE, 40, 2, 99, &a);
		sim_swing(PITCH_CURVE, 40, 2, 99, &h);
		CHECK(a.r == h.r && a.dist_m == h.dist_m, "같은 seed → 같은 결과");
	}

	/* 모든 오차에서 배열이 넘치지 않는다 */
	{
		int ok = 1;

		for (long e = -200; e <= 200; e += 5)
			for (int k = 0; k < 2; k++) {
				unsigned c = k ? FULL_SWING_CLICKS : 1;

				sim_swing(PITCH_FAST, e, c, (unsigned)e + 500u, &h);
				if (h.n < 0 || h.n > SIM_PATH_MAX)
					ok = 0;
			}
		CHECK(ok, "어떤 스윙도 path[800]을 넘지 않는다");
	}
}

int main(void)
{
	print_table();
	test_rules();
	printf("%d/%d passed\n", total - fails, total);
	return fails ? 1 : 0;
}
