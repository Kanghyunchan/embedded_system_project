/*
 * field.c - 구장과 수비수 (3D 기본 도형만)                   담당: C
 *
 * 구장 치수는 sim.h 상수를 그대로 쓴다 (펜스 85/100m, 높이 3m). 화면과 판정이 같은 구장이어야 한다.
 */
#include <math.h>
#include <stddef.h>
#include "stadium.h"

void field_draw(void)
{
	/* 잔디: 원점이 홈플레이트. 외야까지 덮는 큰 평면 */
	DrawPlane(sim_to_rl(0, 60, 0), (Vector2){ 240, 240 }, (Color){ 46, 125, 50, 255 });
	/* 홈플레이트 */
	DrawCube(sim_to_rl(0, 0, 0.02f), 0.6f, 0.04f, 0.6f, RAYWHITE);

	/*
	 * TODO(C): 1단계 (12/5까지, 노트북에서 --demo로 확인)
	 *  - 펜스: φ = -45° ~ +45°를 3°씩 나눠 각 칸에 DrawCube (거리 sim_fence_dist(φ), 높이 SIM_FENCE_H)
	 *          칸 위치 = (x = -d·sin φ, y = d·cos φ), 회전은 DrawCubeV + rlRotatef 또는 짧은 칸으로 근사
	 *  - 파울 라인: 홈에서 φ = ±45° 방향으로 DrawLine3D
	 *  - 내야 흙: 홈 중심 반지름 29m 부채꼴 (DrawCylinder 얇게 + 잔디색 다이아몬드로 덮기 등)
	 *  - 베이스 3개: 1루 (19.4, 19.4), 2루 (0, 27.4), 3루 (-19.4, 19.4) 근처 흰 상자
	 */
}

void fielders_draw(const struct scene *sc, float t)
{
	const struct hit *h = (sc->mode == SC_HIT) ? &sc->hit : NULL;

	for (int i = 0; i < SIM_NFIELDERS; i++) {
		Vector3 p = fielder_at(h, i, t);

		/* 캡슐: 키 1.8m */
		DrawCapsule((Vector3){ p.x, 0.4f, p.z }, (Vector3){ p.x, 1.4f, p.z }, 0.4f, 8, 4,
			    (h && i == h->fielder) ? GOLD : (Color){ 30, 60, 160, 255 });
	}
}
