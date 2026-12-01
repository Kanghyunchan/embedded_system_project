/*
 * scene.c - 받은 궤적을 시간에 맞춰 재생                     담당: C
 *
 * 물리 계산을 다시 하지 않는다. path(10ms 간격)를 선형 보간할 뿐이다.
 */
#include <math.h>
#include "stadium.h"

#define AFTER_S		1.5f	/* 공이 잡힌(멈춘) 뒤 장면을 보여주는 시간 */

float scene_anim_len(const struct hit *h)
{
	float end = h->n > 0 ? h->path[h->n - 1].t : 0.0f;

	if (h->fielder >= 0 && h->catch_t > end)
		end = h->catch_t;
	/*
	 * TODO(C): 홈런이면 슬로모션 리플레이 길이를 더한다 (예: 체공 시간 × 2).
	 *  이 값이 MSG_ANIM_LEN으로 baseball에 가므로, 실제 재생 시간과 반드시 같아야 한다.
	 *  짧게 알리면 baseball이 다음 투구로 넘어가 리플레이가 잘린다.
	 */
	return end + AFTER_S;
}

Vector3 ball_at(const struct hit *h, float t)
{
	const struct pt *a, *b;
	float k;
	int i;

	if (h->n <= 0)
		return sim_to_rl(0, 0, SIM_Z0);
	if (t <= h->path[0].t)
		return sim_to_rl(h->path[0].x, h->path[0].y, h->path[0].z);
	/* 10ms 간격이므로 인덱스를 바로 계산 */
	i = (int)((t - h->path[0].t) / (SIM_SAMPLE_MS / 1000.0f));
	if (i >= h->n - 1) {
		a = &h->path[h->n - 1];
		return sim_to_rl(a->x, a->y, a->z);
	}
	a = &h->path[i];
	b = &h->path[i + 1];
	k = (b->t > a->t) ? (t - a->t) / (b->t - a->t) : 0.0f;
	if (k < 0) k = 0;
	if (k > 1) k = 1;
	return sim_to_rl(a->x + (b->x - a->x) * k, a->y + (b->y - a->y) * k,
			 a->z + (b->z - a->z) * k);
}

Vector3 fielder_at(const struct hit *h, int i, float t)
{
	struct sim_xy p = sim_fielders[i];

	if (h && i == h->fielder) {
		/* 물리 모델과 같은 속도로: 반응 0.3초 뒤 7m/s로 catch 지점까지 */
		float dx = h->catch_x - p.x, dy = h->catch_y - p.y;
		float d = sqrtf(dx * dx + dy * dy);
		float run = (t - SIM_REACT_S) * SIM_RUN_MPS;

		if (run > 0 && d > 0.01f) {
			float k = run >= d ? 1.0f : run / d;

			p.x += dx * k;
			p.y += dy * k;
		}
	}
	return sim_to_rl(p.x, p.y, 0.0f);
}
