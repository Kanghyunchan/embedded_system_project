/*
 * camera.c - 카메라 연출                                    담당: C
 *
 * 순서대로 쌓는다. 시간이 모자라면 아래 단계부터 버리고, 고정 카메라는 끝까지 남긴다.
 *   1. 대기·기본: 포수 뒤 고정 화면          (구현됨)
 *   2. 타구 발생: 공을 따라가는 카메라        TODO(C)
 *   3. 착지: 위에서 내려다보는 시점           TODO(C)
 *   4. 홈런: 슬로모션 리플레이 1회            TODO(C) - scene_anim_len()도 같이 늘린다
 */
#include "stadium.h"

static const Vector3 HOME_EYE = { 0.0f, 9.0f, 22.0f };	/* sim (0, -22, 9): 포수 뒤 위 */

void camera_init(Camera3D *cam)
{
	cam->position = HOME_EYE;
	cam->target = sim_to_rl(0, 45, 0);
	cam->up = (Vector3){ 0, 1, 0 };
	cam->fovy = 50.0f;
	cam->projection = CAMERA_PERSPECTIVE;
}

void camera_update(Camera3D *cam, const struct scene *sc, float t)
{
	(void)t;
	if (sc->mode != SC_HIT) {
		camera_init(cam);
		return;
	}
	/*
	 * TODO(C): 공 추적
	 *  b = ball_at(&sc->hit, t)
	 *  cam->target 을 b 쪽으로 부드럽게: target += (b - target) * 0.15  (매 프레임)
	 *  cam->position 은 홈 뒤에서 공 방향으로 조금씩 따라가기
	 *  t > hang_s 이면 위에서 보는 시점: position = 착지점 위 40m, target = 착지점
	 */
	camera_init(cam);
}
