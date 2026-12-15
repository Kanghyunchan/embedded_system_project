/*
 * sim.c - 물리 엔진                                         담당: B
 *
 * 순서: launch(스윙 → 타구 초기값) → fly(궤적 적분) → field(수비·결과)
 * sim_swing()이 이 순서를 엮는다.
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

/* 잡음: 스레드 안전을 위해 호출마다 지역 rng 상태를 전달 (같은 seed = 같은 결과) */
static float noise_unit(uint32_t *rng)	/* -1 ~ +1 */
{
	*rng = *rng * 1664525u + 1013904223u;
	return (float)(*rng >> 8) / (float)(1u << 24) * 2.0f - 1.0f;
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
 */
static void launch(enum pitch p, long err_ms, unsigned clicks, struct hit *h, uint32_t *rng)
{
	float e = (float)err_ms;
	int full = clicks >= FULL_SWING_CLICKS;
	float q = 1.0f - fabsf(e) / (float)SIM_MISS_MS;
	float vmax = full ? SIM_VMAX_FULL : SIM_VMAX_CONTACT;
	float theta = (full ? SIM_THETA_FULL : SIM_THETA_CONTACT) + SIM_THETA_PER_MS * e;
	float phi = SIM_PHI_PER_MS * e;

	if (q < 0.0f)
		q = 0.0f;
	if (p == PITCH_CURVE)
		theta += SIM_THETA_CURVE;

	theta += SIM_NOISE_DEG * noise_unit(rng);
	phi += SIM_NOISE_DEG * noise_unit(rng);

	h->v0 = SIM_V_MIN + (vmax - SIM_V_MIN) * q;
	h->theta_deg = theta;
	h->phi_deg = phi;
}

/*
 * 2. 궤적 적분 (1ms 반암시적 오일러)
 */
static enum fly_end fly(struct hit *h, float *land_vh)
{
	float th = DEG2RAD(h->theta_deg);
	float ph = DEG2RAD(h->phi_deg);
	float vh0 = h->v0 * cosf(th);
	float vx = -vh0 * sinf(ph);
	float vy = vh0 * cosf(ph);
	float vz = h->v0 * sinf(th);
	float x = 0.0f, y = 0.0f, z = SIM_Z0;
	float fence = sim_fence_dist(h->phi_deg);
	int max_steps = SIM_PATH_MAX * SIM_SAMPLE_MS;
	int step;

	h->n = 0;
	h->path[h->n++] = (struct pt){ 0.0f, x, y, z };

	for (step = 1; step < max_steps; step++) {
		float s = sqrtf(vx * vx + vy * vy + vz * vz);
		float ax = -SIM_K_DRAG * s * vx;
		float ay = -SIM_K_DRAG * s * vy;
		float az = -SIM_K_DRAG * s * vz - SIM_G;
		float t, d;

		/* 반암시적 오일러: 속도를 먼저 갱신하고 그 속도로 위치 갱신 */
		vx += ax * SIM_DT;
		vy += ay * SIM_DT;
		vz += az * SIM_DT;

		x += vx * SIM_DT;
		y += vy * SIM_DT;
		z += vz * SIM_DT;

		t = step * SIM_DT;
		d = sqrtf(x * x + y * y);

		if (step % SIM_SAMPLE_MS == 0 && h->n < SIM_PATH_MAX)
			h->path[h->n++] = (struct pt){ t, x, y, z > 0.0f ? z : 0.0f };

		if (d >= fence) {
			h->land_x = x;
			h->land_y = y;
			h->hang_s = t;
			h->dist_m = d;
			if (land_vh)
				*land_vh = sqrtf(vx * vx + vy * vy);
			return z > SIM_FENCE_H ? FLY_HOMER : FLY_WALL;
		}
		if (z <= 0.0f) {
			h->land_x = x;
			h->land_y = y;
			h->hang_s = t;
			h->dist_m = d;
			if (land_vh)
				*land_vh = sqrtf(vx * vx + vy * vy);
			return FLY_LANDED;
		}
	}

	h->land_x = x;
	h->land_y = y;
	h->hang_s = max_steps * SIM_DT;
	h->dist_m = sqrtf(x * x + y * y);
	if (land_vh)
		*land_vh = sqrtf(vx * vx + vy * vy);
	return FLY_LANDED;
}

static float fielder_eta(int i, float px, float py)
{
	float dx = px - sim_fielders[i].x;
	float dy = py - sim_fielders[i].y;
	float r = sqrtf(dx * dx + dy * dy);
	float run = r - SIM_REACH_M;

	if (run < 0.0f)
		run = 0.0f;
	return SIM_REACT_S + run / SIM_RUN_MPS;
}

static int fastest_fielder(int lo, int hi, float px, float py, float *best_t)
{
	int best = lo;
	float bt = fielder_eta(lo, px, py);
	int i;

	for (i = lo + 1; i <= hi; i++) {
		float t = fielder_eta(i, px, py);

		if (t < bt) {
			bt = t;
			best = i;
		}
	}
	*best_t = bt;
	return best;
}

static enum result hit_by_time(float catch_t)
{
	if (catch_t < SIM_SINGLE_S)
		return R_SINGLE;
	if (catch_t < SIM_DOUBLE_S)
		return R_DOUBLE;
	return R_TRIPLE;
}

/*
 * 3. 수비와 결과
 */
static void field(struct hit *h, int wall, float land_vh)
{
	float eta;
	int f;

	/* (c) 펜스 맞음: 반발·처리 시간(+0.6s)을 반영하고 최소 2루타 (깊으면 3루타) */
	if (wall) {
		f = fastest_fielder(0, SIM_NFIELDERS - 1, h->land_x, h->land_y, &eta);
		h->fielder = f;
		h->catch_t = (eta > h->hang_s ? eta : h->hang_s) + 0.6f;
		h->catch_x = h->land_x;
		h->catch_y = h->land_y;
		h->r = h->catch_t >= SIM_DOUBLE_S ? R_TRIPLE : R_DOUBLE;
		return;
	}

	/* (b) 땅볼: 착지 후 튀고(×SIM_BOUNCE) 감속(SIM_ROLL_DECEL)하며 굴러감 */
	if (h->theta_deg < SIM_GROUND_DEG) {
		float ph = DEG2RAD(h->phi_deg);
		float ux = -sinf(ph);
		float uy = cosf(ph);
		float fence = sim_fence_dist(h->phi_deg);
		float rx = h->land_x, ry = h->land_y;
		float v = land_vh * SIM_BOUNCE;
		float prev_t = h->hang_s;

		/* 착지 시점에 투수·포수·내야수(0~5)가 도착 가능하면 즉시 땅볼 아웃 */
		f = fastest_fielder(0, 5, rx, ry, &eta);
		if (eta <= prev_t) {
			h->fielder = f;
			h->catch_t = prev_t;
			h->catch_x = rx;
			h->catch_y = ry;
			h->r = R_OUT_GROUND;
			return;
		}

		while (h->n < SIM_PATH_MAX && v > 0.0f) {
			float t = h->n * (SIM_SAMPLE_MS * SIM_DT);
			float dt = t - prev_t;
			float v_new, ds, d;

			if (dt < 0.0f)
				dt = 0.0f;
			v_new = v - SIM_ROLL_DECEL * dt;
			if (v_new < 0.0f)
				v_new = 0.0f;
			ds = 0.5f * (v + v_new) * dt;
			rx += ux * ds;
			ry += uy * ds;
			v = v_new;
			prev_t = t;

			d = sqrtf(rx * rx + ry * ry);
			if (d >= fence && d > 0.0f) {
				rx = rx * (fence / d);
				ry = ry * (fence / d);
				v = 0.0f;
			}

			h->path[h->n++] = (struct pt){ t, rx, ry, 0.0f };

			/* 투수·포수·내야수(0~5)가 길목에 먼저 닿으면 땅볼 아웃 */
			f = fastest_fielder(0, 5, rx, ry, &eta);
			if (eta <= t) {
				h->fielder = f;
				h->catch_t = t;
				h->catch_x = rx;
				h->catch_y = ry;
				h->r = R_OUT_GROUND;
				return;
			}

			/* 외야수(6~8)가 내야를 빠진 땅볼에 닿으면 안타 확정 */
			f = fastest_fielder(6, SIM_NFIELDERS - 1, rx, ry, &eta);
			if (eta <= t) {
				h->fielder = f;
				h->catch_t = t;
				h->catch_x = rx;
				h->catch_y = ry;
				h->r = hit_by_time(t);
				return;
			}
		}

		/* 공이 멈춘 뒤 가장 빨리 도착하는 수비수 (투수·포수·내야수의 빠른 처리는 땅볼 아웃) */
		f = fastest_fielder(0, SIM_NFIELDERS - 1, rx, ry, &eta);
		h->fielder = f;
		h->catch_t = eta > prev_t ? eta : prev_t;
		h->catch_x = rx;
		h->catch_y = ry;
		h->r = (f <= 5 && h->catch_t < 2.2f) ? R_OUT_GROUND : hit_by_time(h->catch_t);
		return;
	}

	/* (a) 뜬공: 수비수가 체공 시간 안에 낙하 지점에 도착하면 뜬공 아웃 */
	f = fastest_fielder(0, SIM_NFIELDERS - 1, h->land_x, h->land_y, &eta);
	h->fielder = f;
	h->catch_x = h->land_x;
	h->catch_y = h->land_y;
	if (eta <= h->hang_s) {
		h->catch_t = h->hang_s;
		h->r = R_OUT_FLY;
	} else {
		h->catch_t = eta;
		h->r = hit_by_time(eta);
	}
}

void sim_swing(enum pitch p, long err_ms, unsigned clicks, unsigned seed, struct hit *out)
{
	uint32_t rng = seed ? seed : 1;
	enum fly_end end;
	float land_vh = 0.0f;

	memset(out, 0, sizeof(*out));
	out->fielder = -1;

	if (labs(err_ms) > SIM_MISS_MS) {
		out->r = R_WHIFF;
		return;
	}

	launch(p, err_ms, clicks, out, &rng);

	if (fabsf(out->phi_deg) > SIM_FOUL_DEG) {
		out->r = R_FOUL;
		fly(out, NULL);		/* 화면에 파울 타구를 보여주기 위해 궤적만 만든다 */
		return;
	}

	end = fly(out, &land_vh);
	if (end == FLY_HOMER) {
		out->r = R_HOMER;
		return;
	}
	field(out, end == FLY_WALL, land_vh);
}
