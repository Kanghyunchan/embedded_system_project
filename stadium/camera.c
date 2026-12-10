/*
 * camera.c - 카메라 연출                                    담당: C
 *
 *   1. 대기·헛스윙: 포수 뒤 고정 화면
 *   2. 타구 발생: 공 뒤를 따라가는 카메라
 *   3. 착지: 공이 떨어진 곳(수비수가 잡은 곳)을 위에서 내려다보는 시점
 *   4. 홈런 슬로모션 리플레이  TODO(C, 선택) - scene_anim_len()도 같이 늘린다
 *
 * 부드러운 이동 = 지수 평활: 매 프레임 "현재 += (목표 - 현재) * k".
 * 남은 거리의 일부만 다가가므로 이전 프레임 값을 static에 기억한다.
 * 카메라는 물리를 다시 계산하지 않는다. ball_at()으로 받은 궤적을 보간할 뿐이다.
 * 아래 계산은 전부 raylib 좌표 (x, 높이, -y). sim 좌표는 sim_to_rl()로 한 번만 바꾼다.
 */

#include "stadium.h"
#include <math.h>
#include "raymath.h"

static const Vector3 HOME_EYE = { 0.0f, 9.0f, 22.0f };	/* sim (0, -22, 9): 포수 뒤 위 */

#define CHASE_BACK_M	18.0f	/* 공 뒤로 떨어지는 거리 */
#define CHASE_UP_M	8.0f	/* 공보다 위 */
#define TOP_UP_M	45.0f	/* 착지 시점 높이 */
#define TOP_BACK_M	12.0f	/* 착지점에서 홈 쪽으로 비켜 둠 (정확히 수직이면 up 벡터와 겹쳐 화면이 깨짐) */
#define K_TARGET	0.15f	/* 보는 곳은 빠르게 */
#define K_POS		0.06f	/* 눈 위치는 느리게 → "먼저 쳐다보고 몸이 따라가는" 느낌 */

/* 기본 시점이 보는 곳: 내야 너머. camera_init보다 먼저 정의해야 한다 (12/9 빌드 에러) */
static Vector3 home_target(void)
{
	return sim_to_rl(0, 45, 0);
}

void camera_init(Camera3D *cam)
{
	cam->position = HOME_EYE;
	cam->target = home_target();
	cam->up = (Vector3){ 0, 1, 0 };
	cam->fovy = 50.0f;
	cam->projection = CAMERA_PERSPECTIVE;
}

/*
 * 홈 → p 방향의 수평 단위 벡터 (높이 성분 0).
 * 막 맞은 직후에는 공이 홈 근처라 길이가 0에 가깝다 → 0으로 나누면 NaN이라 화면이 사라진다.
 * 1m 미만이면 중견수 방향(raylib -Z)을 쓴다.
 */
static Vector3 flat_dir_from_home(Vector3 p)
{
	float len = sqrtf(p.x * p.x + p.z * p.z);

	if (len < 1.0f)
		return (Vector3){ 0, 0, -1 };
	return (Vector3){ p.x / len, 0, p.z / len };
}

/* fps가 떨어져도 1초에 다가가는 정도가 같도록: k를 60fps 기준값에서 dt로 환산 */
static float k_for_dt(float k60)
{
	float dt = GetFrameTime();

	if (dt <= 0.0f || dt > 0.1f)
		dt = 1.0f / 60.0f;
	return 1.0f - powf(1.0f - k60, dt * 60.0f);
}

void camera_update(Camera3D *cam, const struct scene *sc, float t)
{
	static uint32_t last_seq;
	static Vector3 cur_pos, cur_tgt;
	Vector3 want_pos, want_tgt;

	/* 1. 대기·헛스윙: 포수 뒤 고정. 다음 타구는 여기서 출발한다 */
	if (sc->mode != SC_HIT) {
		camera_init(cam);
		cur_pos = cam->position;
		cur_tgt = cam->target;
		return;
	}

	/* 새 타구가 오면 포수 뒤에서 다시 시작 */
	if (sc->seq != last_seq) {
		last_seq = sc->seq;
		cur_pos = HOME_EYE;
		cur_tgt = home_target();
	}

	if (t < sc->hit.hang_s) {
		/* 2. 공 추적: 공을 보고, 공 뒤(홈 쪽) 18m · 위 8m에서 따라간다 */
		Vector3 b = ball_at(&sc->hit, t);
		Vector3 d = flat_dir_from_home(b);

		want_tgt = b;
		want_pos = Vector3Add(Vector3Subtract(b, Vector3Scale(d, CHASE_BACK_M)),
				      (Vector3){ 0, CHASE_UP_M, 0 });
		if (want_pos.y < 2.0f)
			want_pos.y = 2.0f;	/* 땅 밑으로 들어가지 않게 */
	} else {
		/* 3. 착지 후: 수비수가 잡은 곳(없으면 착지점)을 위에서 */
		float x = sc->hit.fielder >= 0 ? sc->hit.catch_x : sc->hit.land_x;
		float y = sc->hit.fielder >= 0 ? sc->hit.catch_y : sc->hit.land_y;
		Vector3 g = sim_to_rl(x, y, 0);
		Vector3 d = flat_dir_from_home(g);

		want_tgt = g;
		want_pos = Vector3Add(Vector3Subtract(g, Vector3Scale(d, TOP_BACK_M)),
				      (Vector3){ 0, TOP_UP_M, 0 });
	}

	/* 지수 평활: 남은 거리의 k만큼만 다가간다 */
	cur_tgt = Vector3Lerp(cur_tgt, want_tgt, k_for_dt(K_TARGET));
	cur_pos = Vector3Lerp(cur_pos, want_pos, k_for_dt(K_POS));

	cam->position = cur_pos;
	cam->target = cur_tgt;
	cam->up = (Vector3){ 0, 1, 0 };
	cam->fovy = 50.0f;
	cam->projection = CAMERA_PERSPECTIVE;
}
