/*
 * sim.c - 물리 엔진                                         담당: B
 *
 * 순서: launch(스윙 → 타구 초기값) → fly(궤적 적분) → field(수비·결과)
 * sim_swing()이 이 순서를 이미 엮어 두었다. TODO(B) 세 함수만 채우면 된다.
 * 결과 확인: cd app && make sim   (오차별 결과 표 + 기본 검사)
 *
 * 규칙: 물리 계산은 여기 한 곳에서만 한다. 렌더러는 out->path를 재생만 한다.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "sim.h"

#define DEG2RAD(d)	((d) * 3.14159265f / 180.0f)

/* 내야 4명은 홈에서 25~30m, 외야 3명은 75~85m */
const struct sim_xy sim_fielders[SIM_NFIELDERS] = {
	{   0.0f, 18.4f },	/* 0 투수 */
	{   0.0f, -1.0f },	/* 1 포수 */
	{  19.0f, 22.0f },	/* 2 1루수 */
	{   8.0f, 28.0f },	/* 3 2루수 */
	{ -19.0f, 22.0f },	/* 4 3루수 */
	{  -8.0f, 28.0f },	/* 5 유격수 */
	{ -28.0f, 76.0f },	/* 6 좌익수 */
	{   0.0f, 82.0f },	/* 7 중견수 */
	{  28.0f, 76.0f },	/* 8 우익수 */
};

/* 잡음: 시스템 rand()와 섞이지 않게 자체 난수 (같은 seed = 같은 결과) */
static uint32_t rng_state;

static float __attribute__((unused)) noise_unit(void)	/* -1 ~ +1 */
{
	rng_state = rng_state * 1664525u + 1013904223u;
	return (float)(rng_state >> 8) / (float)(1u << 24) * 2.0f - 1.0f;
}

float sim_fence_dist(float phi_deg)
{
	float a = fabsf(phi_deg) / SIM_FOUL_DEG;

	if (a > 1.0f)
		a = 1.0f;
	return SIM_FENCE_CENTER + (SIM_FENCE_SIDE - SIM_FENCE_CENTER) * a;
}

/* fly()가 어떻게 끝났는지 */
enum fly_end {
	FLY_LANDED,	/* 펜스 안에 떨어짐 */
	FLY_HOMER,	/* 펜스 위치를 3m 넘는 높이로 지남 */
	FLY_WALL,	/* 펜스 위치를 3m 이하로 지남 → 펜스 앞에 멈춤 */
};

/*
 * 1. 스윙 → 타구 초기값
 *
 * TODO(B):
 *   e = err_ms, full = clicks >= FULL_SWING_CLICKS
 *   q     = 1 - |e| / SIM_MISS_MS                       (0~1)
 *   v0    = SIM_V_MIN + (vmax - SIM_V_MIN) * q          vmax: 컨택 38 / 풀 48
 *   theta = 기준각 + SIM_THETA_PER_MS * e (+ 변화구면 SIM_THETA_CURVE)
 *   phi   = SIM_PHI_PER_MS * e
 *   theta, phi 에 각각 SIM_NOISE_DEG * noise_unit() 더하기
 *   결과를 h->v0, h->theta_deg, h->phi_deg 에 저장
 */
static void launch(enum pitch p, long err_ms, unsigned clicks, struct hit *h)
{
	(void)p;
	(void)err_ms;
	(void)clicks;
	(void)h;
}

/*
 * 2. 궤적 적분 (1ms 반암시적 오일러)
 *
 * TODO(B):
 *   시작: 위치 (0, 0, SIM_Z0), 속도
 *     vh = v0·cos θ (수평), vz = v0·sin θ
 *     vx = -vh·sin φ, vy = vh·cos φ          (sim.h 좌표계 참고)
 *   매 단계 (dt = SIM_DT):
 *     s = |v|,  a = -SIM_K_DRAG·s·v  (+ z축에 -SIM_G)
 *     v += a·dt  먼저, 그다음  p += v·dt   ← 반암시적: 순서가 중요
 *     10ms마다 path[n++] = {t, x, y, z}   (n == SIM_PATH_MAX면 그만 저장)
 *   끝나는 조건 (먼저 걸리는 것):
 *     수평 거리 d가 sim_fence_dist(φ) 이상이 된 순간
 *        z > SIM_FENCE_H 이면 FLY_HOMER, 아니면 FLY_WALL (그 지점이 land_x/y)
 *     z <= 0 → FLY_LANDED (land_x/y = 그 지점)
 *   끝날 때 h->land_x, land_y, hang_s(= t), dist_m(= d) 저장
 *   땅볼(θ < 10°)도 같은 식으로 첫 착지까지 간다. 굴러가는 건 field()에서.
 */
static enum fly_end fly(struct hit *h)
{
	(void)h;
	return FLY_LANDED;
}

/*
 * 3. 수비와 결과
 *
 * TODO(B):
 *   (a) 뜬공 (θ >= SIM_GROUND_DEG, FLY_LANDED):
 *       수비수 i마다 낙하 지점까지 거리 r_i,
 *       도착 시각 = SIM_REACT_S + max(0, r_i - SIM_REACH_M) / SIM_RUN_MPS
 *       도착 시각 <= hang_s 인 수비수가 있으면 R_OUT_FLY (가장 빨리 도착한 수비수)
 *   (b) 땅볼 (θ < SIM_GROUND_DEG):
 *       착지 후 속도 × SIM_BOUNCE 로 같은 방향으로 굴러가며 SIM_ROLL_DECEL 로 감속.
 *       굴러가는 길을 10ms씩 따라가며 path에 이어 붙이고,
 *       어떤 내야수(2~5)가 그 점에 공보다 먼저 닿으면 R_OUT_GROUND
 *   (c) 펜스 맞음 (wall == 1): 공은 펜스 앞 (land_x, land_y)에 멈춘다
 *   (d) 아웃이 아니면 안타: 공이 멈추거나 수비수가 닿는 가장 빠른 시각 = catch_t
 *       catch_t < SIM_SINGLE_S → R_SINGLE, < SIM_DOUBLE_S → R_DOUBLE, 그 외 R_TRIPLE
 *   어느 경우든 h->fielder, catch_t, catch_x, catch_y 를 채운다 (렌더러가 씀).
 *   path는 catch_t 이후 점을 넣지 않는다.
 */
static void field(struct hit *h, int wall)
{
	(void)wall;
	h->r = R_OUT_FLY;
}

void sim_swing(enum pitch p, long err_ms, unsigned clicks, unsigned seed, struct hit *out)
{
	enum fly_end end;

	memset(out, 0, sizeof(*out));
	out->fielder = -1;
	rng_state = seed ? seed : 1;

	if (labs(err_ms) > SIM_MISS_MS) {
		out->r = R_WHIFF;
		return;
	}

	launch(p, err_ms, clicks, out);

	if (fabsf(out->phi_deg) > SIM_FOUL_DEG) {
		out->r = R_FOUL;
		fly(out);		/* 화면에 파울 타구를 보여주기 위해 궤적만 만든다 */
		return;
	}

	end = fly(out);
	if (end == FLY_HOMER) {
		out->r = R_HOMER;
		return;
	}
	field(out, end == FLY_WALL);
}
