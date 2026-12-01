/*
 * stadium.h - 중계 화면 프로세스 공용 선언                  담당: C
 *
 * stadium은 드라이버를 열지 않는다. baseball이 보낸 struct hit(궤적)를 재생만 한다.
 * 물리 계산을 여기서 다시 하지 않는다 (판정과 화면이 어긋나지 않게).
 * 예외: 기대 타율(montecarlo.c)은 같은 sim.c를 그대로 호출한다.
 *
 * 좌표 변환: sim (x 오른쪽, y 중견수 방향, z 위) → raylib (X, Y 위, Z 화면 밖)
 *   raylib = (x, z, -y)   ← sim_to_rl()만 쓴다
 */
#ifndef STADIUM_H
#define STADIUM_H

#include <stdint.h>
#include "raylib.h"
#include "bb_stadium.h"

#define SCREEN_W	1280
#define SCREEN_H	720
#define TARGET_FPS	60

enum scene_mode {
	SC_WAIT,	/* 투구 대기: 고정 카메라, 화면 정지 */
	SC_HIT,		/* 타구 재생 중 */
	SC_MISS,	/* 헛스윙·루킹·파울 문구 */
};

struct scene {
	enum scene_mode mode;
	uint32_t seq;
	double t_start;		/* 재생 시작 시각 (GetTime) */
	float anim_len_s;	/* 재생 예정 시간 = ANIM_LEN으로 알린 값 */
	int done_sent;
	int32_t miss;		/* SC_MISS일 때 결과 */
	int32_t pitch, err_ms;	/* 기대 타율 계산용 */
	uint32_t clicks;
	struct hit hit;
};

static inline Vector3 sim_to_rl(float x, float y, float z)
{
	return (Vector3){ x, z, -y };
}

/* scene.c */
float scene_anim_len(const struct hit *h);	/* 리플레이 포함 재생 시간(초) */
Vector3 ball_at(const struct hit *h, float t);	/* 궤적 보간 */
Vector3 fielder_at(const struct hit *h, int i, float t);

/* net.c - 서버 소켓 */
int net_listen(void);				/* 실패해도 화면은 뜬다 (-1) */
void net_poll(struct scene *sc);		/* 매 프레임: accept + 메시지 받기 */
void net_send_anim_len(uint32_t seq, uint32_t ms);
void net_send_done(uint32_t seq);

/* field.c */
void field_draw(void);
void fielders_draw(const struct scene *sc, float t);

/* camera.c */
void camera_init(Camera3D *cam);
void camera_update(Camera3D *cam, const struct scene *sc, float t);

/* montecarlo.c */
void mc_start(void);				/* 코어 3에 고정한 작업 스레드 */
void mc_request(int32_t pitch, int32_t err_ms, uint32_t clicks);
int mc_result(float *avg);			/* 1 = 새 결과 있음 */
int mc_bench(void);				/* stadium --bench: 실험 4 */

/* demo.c - 렌더러 단독 개발용 가짜 타구 */
void demo_next(struct scene *sc);

#endif /* STADIUM_H */
