/*
 * field.c - 구장과 수비수 (3D 기본 도형만)                   담당: C
 *
 * 구장 치수는 sim.h 상수를 그대로 쓴다 (펜스 85/100m, 높이 3m). 화면과 판정이 같은 구장이어야 한다.
 * 좌표는 sim 좌표로 생각하고 sim_to_rl()로 바꿔 그린다 (stadium.h).
 *
 * 야구장 치수: 베이스 간 27.43m(90피트), 투수판은 홈에서 18.4m.
 *   홈 (0, 0), 1루 (19.4, 19.4), 2루 (0, 38.8), 3루 (-19.4, 19.4)
 */
#include <math.h>
#include <stddef.h>
#include "stadium.h"
#include "rlgl.h"	/* raylib.h 다음에 (행렬 push/pop) */

#define BASE_HALF	19.4f	/* 27.43 / √2 */
#define FENCE_STEP	3.0f	/* 펜스를 3°짜리 판으로 나눠 그린다 */

static const Color GRASS = { 46, 125, 50, 255 };
static const Color GRASS_IN = { 56, 142, 60, 255 };
static const Color DIRT = { 166, 112, 66, 255 };
static const Color FENCE = { 25, 60, 120, 255 };

/* 방향각 φ(도), 수평 거리 d → sim 좌표 (sim.h: x = -d·sin φ, y = d·cos φ) */
static void polar(float phi_deg, float d, float *x, float *y)
{
	float r = phi_deg * 3.14159265f / 180.0f;

	*x = -d * sinf(r);
	*y = d * cosf(r);
}

/*
 * sim 좌표의 두 점 (x0, y0) → (x1, y1)을 잇는 상자 (벽·선).
 * raylib DrawCube는 회전이 없어서, 원점에 상자를 그리고 rlgl 행렬로 옮기고 돌린다.
 */
static void segment(float x0, float y0, float x1, float y1, float h, float thick, Color c)
{
	Vector3 a = sim_to_rl(x0, y0, 0), b = sim_to_rl(x1, y1, 0);
	float dx = b.x - a.x, dz = b.z - a.z;
	float len = sqrtf(dx * dx + dz * dz);
	float yaw = atan2f(-dz, dx) * 180.0f / 3.14159265f;	/* Y축 회전: +X를 선분 방향으로 */

	rlPushMatrix();
	rlTranslatef((a.x + b.x) / 2, h / 2, (a.z + b.z) / 2);
	rlRotatef(yaw, 0, 1, 0);
	DrawCube((Vector3){ 0, 0, 0 }, len, h, thick, c);
	rlPopMatrix();
}

static void draw_fence(void)
{
	for (float phi = -SIM_FOUL_DEG; phi < SIM_FOUL_DEG - 0.01f; phi += FENCE_STEP) {
		float x0, y0, x1, y1;

		polar(phi, sim_fence_dist(phi), &x0, &y0);
		polar(phi + FENCE_STEP, sim_fence_dist(phi + FENCE_STEP), &x1, &y1);
		segment(x0, y0, x1, y1, SIM_FENCE_H, 0.6f, FENCE);
	}
}

static void draw_foul_lines(void)
{
	float x, y;

	polar(SIM_FOUL_DEG, sim_fence_dist(SIM_FOUL_DEG), &x, &y);
	segment(0, 0, x, y, 0.24f, 0.2f, RAYWHITE);
	polar(-SIM_FOUL_DEG, sim_fence_dist(-SIM_FOUL_DEG), &x, &y);
	segment(0, 0, x, y, 0.24f, 0.2f, RAYWHITE);
}

/* sim (0, 19.4) 중심, 45° 돌린 정사각형 판 (내야 마름모) */
static void diamond(float side, float y, Color c)
{
	rlPushMatrix();
	rlTranslatef(0, y, -BASE_HALF);		/* sim (0, 19.4) → raylib (0, y, -19.4) */
	rlRotatef(45, 0, 1, 0);
	DrawCube((Vector3){ 0, 0, 0 }, side, 0.02f, side, c);
	rlPopMatrix();
}

static void draw_infield(void)
{
	/*
	 * 바닥 판은 높이를 수 cm씩 띄워 겹쳐 그린다 (같은 높이면 깊이 값이 겹쳐 깜빡인다).
	 *   잔디 평면 0 < 흙 0.06 < 내야 잔디 0.10 < 마운드·베이스
	 */
	diamond(36.0f, 0.06f, DIRT);			/* 베이스 라인 바깥까지 흙 */
	DrawCylinder(sim_to_rl(0, 0, 0.05f), 5.0f, 5.0f, 0.02f, 32, DIRT);	/* 홈 주변 */
	diamond(23.5f, 0.10f, GRASS_IN);		/* 베이스 안쪽 잔디 */

	/* 투수 마운드 */
	DrawCylinder(sim_to_rl(0, 18.4f, 0.11f), 2.7f, 2.7f, 0.25f, 24, DIRT);

	/* 베이스와 홈플레이트 */
	DrawCube(sim_to_rl(BASE_HALF, BASE_HALF, 0.16f), 0.5f, 0.08f, 0.5f, RAYWHITE);
	DrawCube(sim_to_rl(0, 2 * BASE_HALF, 0.16f), 0.5f, 0.08f, 0.5f, RAYWHITE);
	DrawCube(sim_to_rl(-BASE_HALF, BASE_HALF, 0.16f), 0.5f, 0.08f, 0.5f, RAYWHITE);
	DrawCube(sim_to_rl(0, 0, 0.16f), 0.6f, 0.08f, 0.6f, RAYWHITE);
}

void field_draw(void)
{
	/* 잔디: 원점이 홈플레이트. 외야까지 덮는 큰 평면 */
	DrawPlane(sim_to_rl(0, 60, 0), (Vector2){ 260, 260 }, GRASS);
	draw_infield();
	draw_foul_lines();
	draw_fence();
}

void fielders_draw(const struct scene *sc, float t)
{
	const struct hit *h = (sc->mode == SC_HIT) ? &sc->hit : NULL;

	for (int i = 0; i < SIM_NFIELDERS; i++) {
		Vector3 p = fielder_at(h, i, t);

		/* 캡슐: 키 1.8m. 공을 처리하는 수비수는 금색 */
		DrawCapsule((Vector3){ p.x, 0.4f, p.z }, (Vector3){ p.x, 1.4f, p.z }, 0.4f, 8, 4,
			    (h && i == h->fielder) ? GOLD : (Color){ 30, 60, 160, 255 });
	}
}
