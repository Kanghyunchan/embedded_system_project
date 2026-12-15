/*
 * sim.h - 물리 엔진: 스윙 → 타구 → 궤적 → 수비 → 결과           담당: B
 *
 * 하드웨어를 모른다. 노트북에서 test/test_sim.c로 결과 표를 뽑아 밸런스를 맞춘다.
 * stadium(렌더러)도 같은 sim.c를 컴파일해서 기대 타율(몬테카를로)에 쓴다.
 *
 * 좌표계 (단위 m, 원점 = 홈플레이트 바닥)
 *   y : 투수·중견수 방향 (+)
 *   x : 1루·우익수 방향 (+), 3루·좌익수 방향 (-)
 *   z : 위 (+)
 *   방향각 φ : 0 = 중앙, + = 좌측(당겨친 타구, x < 0), - = 우측
 *   발사각 θ : 0 = 수평, + = 위
 *
 * 공의 위치: x = -d·sin φ, y = d·cos φ  (d = 홈에서 수평 거리)
 */
#ifndef SIM_H
#define SIM_H

#include <stdint.h>
#include "game.h"

/* ---- 시작값 (설계 문서 "물리 모델" 표). 밸런스 조정은 여기서만 ---- */
#define SIM_MISS_MS	200	/* 오차 절댓값이 이보다 크면 헛스윙 */
#define SIM_V_MIN	15.0f	/* m/s, q = 0일 때 타구 속도 */
#define SIM_VMAX_CONTACT 38.0f
#define SIM_VMAX_FULL	48.0f
#define SIM_THETA_CONTACT 12.0f	/* 도, 기준 발사각 */
#define SIM_THETA_FULL	26.0f
#define SIM_THETA_CURVE	(-4.0f)	/* 변화구는 발사각 -4° */
#define SIM_THETA_PER_MS 0.18f	/* θ = 기준각 + 0.18 × e (기존 0.15에서 +125ms 늦은 팝플라이가 2루타 되던 문제 보정) */
#define SIM_PHI_PER_MS	(-0.27f)	/* φ = -0.27 × e. 파울 경계 약 ±167ms (-0.3이면 150ms라 파울이 너무 많았다) */
#define SIM_FOUL_DEG	45.0f
#define SIM_NOISE_DEG	3.0f	/* θ, φ에 ±3° 잡음 */

#define SIM_G		9.81f
#define SIM_K_DRAG	0.0062f	/* 1/m, k = ρ·Cd·A / (2m) */
#define SIM_Z0		1.0f	/* 타격 높이 */
#define SIM_DT		0.001f	/* 적분 간격 1ms */
#define SIM_SAMPLE_MS	10	/* 궤적 저장 간격 */
#define SIM_PATH_MAX	800	/* 10ms × 800 = 8초에서 자름 */

#define SIM_FENCE_SIDE	85.0f	/* 좌우 펜스 거리 (φ = ±45°) */
#define SIM_FENCE_CENTER 100.0f	/* 중앙 펜스 거리 (φ = 0) */
#define SIM_FENCE_H	3.0f

#define SIM_GROUND_DEG	10.0f	/* θ < 10°면 땅볼 */
#define SIM_BOUNCE	0.6f	/* 착지 후 속도 × 0.6 */
#define SIM_ROLL_DECEL	3.0f	/* m/s², 굴러가는 공 감속 */

#define SIM_REACT_S	0.3f	/* 수비 반응 시간 */
#define SIM_RUN_MPS	7.5f	/* 수비 달리기 속도 (scene.c 3D 수비수 이동도 이 상수 공유) */
#define SIM_REACH_M	1.5f	/* 팔 길이 */

#define SIM_SINGLE_S	3.4f	/* 수비가 공을 잡기까지 3.4초 미만 = 1루타 */
#define SIM_DOUBLE_S	4.2f	/* 3.4~4.2초 = 2루타, 그 이상 = 3루타 (4.0/6.0이면 2·3루타가 거의 안 나왔다) */

#define SIM_NFIELDERS	9

struct sim_xy {
	float x, y;
};

/* 수비수 기본 위치: 0 투수, 1 포수, 2 1루, 3 2루, 4 3루, 5 유격, 6 좌익, 7 중견, 8 우익 */
extern const struct sim_xy sim_fielders[SIM_NFIELDERS];

struct pt {
	float t, x, y, z;	/* 10ms 간격 샘플 */
};

/* 우편함(app/screen.c)에서 memcpy로 렌더 스레드에 넘긴다. 고정 크기 타입은 12/9 이전 소켓 방식(bb_stadium.h, 삭제)의 흔적 */
struct hit {
	int32_t r;		/* enum result: R_FOUL, R_HOMER, R_OUT_FLY ... */
	float v0;		/* 타구 속도 m/s */
	float theta_deg, phi_deg;
	float land_x, land_y;	/* 첫 착지(또는 펜스) 위치 */
	float hang_s;		/* 첫 착지까지 체공 시간 */
	float dist_m;		/* 홈에서 첫 착지까지 수평 거리 */
	int32_t fielder;	/* 공을 처리한 수비수 번호, 없으면 -1 (홈런·파울) */
	float catch_t;		/* 그 수비수가 공에 닿은 시각 (타격 = 0초) */
	float catch_x, catch_y;
	int32_t n;		/* path에 담긴 점 수 */
	struct pt path[SIM_PATH_MAX];
};

/* 방향각 φ(도)에서 펜스까지 거리. 85m(φ = ±45°) ~ 100m(φ = 0) 선형 보간 */
float sim_fence_dist(float phi_deg);

/*
 * 스윙 하나를 시뮬레이션한다.
 *   err_ms : (t1 - t0) - 스윗스팟, 음수 = 빨리 침
 *   clicks : 150ms 창 안의 클릭 수 (FULL_SWING_CLICKS 이상이면 풀스윙)
 *   seed   : 잡음용. 같은 seed면 같은 결과 (테스트·리플레이 재현)
 * out->r에 결과가 들어간다. R_LOOKING, R_EARLY는 호출 전에 응용이 걸러낸다.
 */
void sim_swing(enum pitch p, long err_ms, unsigned clicks, unsigned seed, struct hit *out);

#endif /* SIM_H */
