/*
 * demo.c - 렌더러 단독 개발용 가짜 타구 (./stadium --demo)
 *
 * B의 sim.c가 끝나기 전에도 C가 화면을 만들 수 있게, 공기저항 없는 포물선으로
 * struct hit를 대충 채운다. 판정용이 아니다. 진짜 타구는 ./stadium --fake (fake.c)로 본다.
 */
#include <math.h>
#include <string.h>
#include "stadium.h"

void demo_next(struct scene *sc)
{
	static int k;
	static const float v[] = { 46, 30, 38, 42, 25 };
	static const float th[] = { 28, 8, 35, 20, 50 };
	static const float ph[] = { 5, -25, 30, -10, 0 };
	struct hit *h = &sc->hit;
	float vh, vx, vy, vz, x = 0, y = 0, z = SIM_Z0, t = 0;
	int i = k++ % 5, best = 0;
	float bestd = 1e9f;

	memset(h, 0, sizeof(*h));
	h->v0 = v[i];
	h->theta_deg = th[i];
	h->phi_deg = ph[i];
	vh = h->v0 * cosf(th[i] * 3.14159f / 180);
	vz = h->v0 * sinf(th[i] * 3.14159f / 180);
	vx = -vh * sinf(ph[i] * 3.14159f / 180);
	vy = vh * cosf(ph[i] * 3.14159f / 180);
	while (z > 0 && h->n < SIM_PATH_MAX) {
		h->path[h->n++] = (struct pt){ t, x, y, z };
		t += 0.01f;
		x += vx * 0.01f;
		y += vy * 0.01f;
		z += vz * 0.01f;
		vz -= SIM_G * 0.01f;
	}
	h->land_x = x;
	h->land_y = y;
	h->hang_s = t;
	h->dist_m = sqrtf(x * x + y * y);
	if (h->dist_m > sim_fence_dist(ph[i])) {
		h->r = R_HOMER;
		h->fielder = -1;
	} else {
		for (int f = 0; f < SIM_NFIELDERS; f++) {
			float dx = x - sim_fielders[f].x, dy = y - sim_fielders[f].y;

			if (dx * dx + dy * dy < bestd) {
				bestd = dx * dx + dy * dy;
				best = f;
			}
		}
		h->r = R_SINGLE;
		h->fielder = best;
		h->catch_t = t + 1.0f;
		h->catch_x = x;
		h->catch_y = y;
	}
	sc->mode = SC_HIT;
	sc->seq++;
	sc->done_sent = 0;
	sc->anim_len_s = scene_anim_len(h);
}
