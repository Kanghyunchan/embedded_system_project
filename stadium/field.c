/*
 * field.c - 구장과 수비수 (3D 기본 도형만)                   담당: C
 *
 * 구장 치수는 sim.h 상수를 그대로 쓴다 (펜스 85/100m, 높이 3m). 화면과 판정이 같은 구장이어야 한다.
 * 좌표는 sim 좌표로 생각하고 sim_to_rl()로 바꿔 그린다 (stadium.h).
 *
 * 야구장 치수: 베이스 간 27.43m(90피트), 투수판은 홈에서 18.4m.
 *   홈 (0, 0), 1루 (19.4, 19.4), 2루 (0, 38.8), 3루 (-19.4, 19.4)
 *
 * 12/10 디테일 (판정과 무관한 장식, 전부 기본 도형): 잔디 깎은 줄무늬, 워닝 트랙, 파울 폴,
 * 외야 관중석 3단, 수비수 사람 모양(몸통·머리·글러브), 타석의 타자.
 * 추가 전후의 그리는 시간은 render.c 로그(draw_avg/draw_max)로 비교한다.
 *
 * 12/10 파이 측정: 디테일을 다 켜니 draw 1.6 → 33ms, 20fps로 떨어졌다.
 *   의심 1: DrawSphere 기본값은 16×16 분할 = 구 하나에 약 1,500 정점. 사람 10명 × 구 3개 = 약 46,000 정점/프레임
 *           (그 전 장면 전체가 수천 정점). raylib은 정점을 CPU에서 하나씩 버퍼에 쌓고, 버퍼가 차면 중간에
 *           GPU로 보내며 이전 프레임이 끝나길 기다릴 수 있다 → 구를 6×8 분할로 줄인다(약 300 정점).
 *   의심 2: 잔디 줄무늬를 납작한 상자(삼각형 12개)로 그림 → 평면(2개)으로.
 * 요소별 비용은 BB_DETAIL 환경 변수로 하나씩 꺼 보며 잰다 (아래 detail_on).
 */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include "stadium.h"
#include "rlgl.h"	/* raylib.h 다음에 (행렬 push/pop) */

#define BASE_HALF	19.4f	/* 27.43 / √2 */
#define FENCE_STEP	3.0f	/* 펜스를 3°짜리 판으로 나눠 그린다 */

static const Color GRASS = { 46, 125, 50, 255 };
static const Color GRASS_IN = { 56, 142, 60, 255 };
static const Color DIRT = { 166, 112, 66, 255 };
static const Color FENCE = { 25, 60, 120, 255 };
static const Color GRASS_STRIPE = { 40, 112, 45, 255 };	/* 깎은 방향이 다른 줄 (조금 어둡게) */
static const Color TRACK = { 150, 100, 60, 255 };		/* 워닝 트랙 흙 */
static const Color POLE = { 250, 200, 40, 255 };
static const Color SEAT_A = { 52, 58, 72, 255 };
static const Color SEAT_B = { 70, 78, 96, 255 };
static const Color SKIN = { 230, 190, 150, 255 };
static const Color GLOVE = { 120, 70, 30, 255 };
static const Color TEAM_YOU = { 30, 90, 200, 255 };		/* HUD의 YOU(하늘색)와 같은 계열 */
static const Color TEAM_AI = { 220, 110, 20, 255 };		/* HUD의 AI(주황)와 같은 계열 */

/*
 * BB_DETAIL: 디테일을 비트로 켜고 끈다 (기본 = 전부 켬). 성능 원인 찾기용.
 *   BB_DETAIL=0 ./stadium --fake    → 12/10 이전 화면
 *   1 줄무늬  2 워닝 트랙  4 파울 폴  8 관중석  16 사람 디테일(머리·모자·글러브)  32 궤적 꼬리
 */
#define D_STRIPES	1
#define D_TRACK		2
#define D_POLES		4
#define D_STANDS	8
#define D_PEOPLE	16
#define D_TRAIL		32

int detail_on(int bit)
{
	static int mask = -1;

	if (mask < 0) {
		const char *e = getenv("BB_DETAIL");

		mask = e ? atoi(e) : 0xFF;
	}
	return (mask & bit) != 0;
}

#define SPHERE_RINGS	6	/* 기본 16×16 대신. 멀리서 보는 작은 구라 차이가 안 보인다 */
#define SPHERE_SLICES	8

#define TRACK_W		4.0f	/* 워닝 트랙 폭 (펜스 안쪽) */
#define STRIPE_W	6.0f	/* 잔디 줄무늬 폭 */
#define POLE_H		14.0f
#define STAND_TIERS	3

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

/*
 * 잔디를 깎은 줄무늬: 중견수 방향(sim y)으로 6m마다 색을 번갈아 띠를 깐다.
 * 잔디 평면(0)보다 1cm 위, 흙(0.06)보다 아래라 내야·트랙이 위에 덮인다.
 */
static void draw_grass_stripes(void)
{
	for (int i = 0; i * STRIPE_W < 110.0f; i += 2) {
		float y = 30.0f + i * STRIPE_W + STRIPE_W / 2;

		DrawPlane(sim_to_rl(0, y, 0.01f), (Vector2){ 220.0f, STRIPE_W }, GRASS_STRIPE);
	}
}

/* 워닝 트랙: 펜스 바로 안쪽 4m 흙 띠. 수비수가 "펜스가 가깝다"를 아는 곳 */
static void draw_warning_track(void)
{
	for (float phi = -SIM_FOUL_DEG; phi < SIM_FOUL_DEG - 0.01f; phi += FENCE_STEP) {
		float x0, y0, x1, y1;

		polar(phi, sim_fence_dist(phi) - TRACK_W / 2, &x0, &y0);
		polar(phi + FENCE_STEP, sim_fence_dist(phi + FENCE_STEP) - TRACK_W / 2, &x1, &y1);
		segment(x0, y0, x1, y1, 0.07f, TRACK_W + 0.3f, TRACK);
	}
}

/* 파울 폴: 좌우 펜스 끝의 노란 기둥. 폴 안쪽으로 넘어가면 홈런 */
static void draw_foul_poles(void)
{
	for (int side = -1; side <= 1; side += 2) {
		float x, y;

		polar(side * SIM_FOUL_DEG, sim_fence_dist(side * SIM_FOUL_DEG), &x, &y);
		DrawCylinder(sim_to_rl(x, y, 0), 0.35f, 0.35f, POLE_H, 8, POLE);
	}
}

/*
 * 외야 관중석: 펜스 뒤로 3단. 뒤로 갈수록 높아지는 계단.
 * 펜스 판과 같은 3° 간격 × 3단 = 상자 90개. 색을 번갈아 좌석 구역처럼 보이게 한다.
 */
static void draw_stands(void)
{
	int k = 0;

	for (float phi = -SIM_FOUL_DEG; phi < SIM_FOUL_DEG - 0.01f; phi += FENCE_STEP, k++) {
		for (int tier = 0; tier < STAND_TIERS; tier++) {
			float back = 3.0f + tier * 4.0f;	/* 펜스에서 뒤로 */
			float x0, y0, x1, y1;

			polar(phi, sim_fence_dist(phi) + back, &x0, &y0);
			polar(phi + FENCE_STEP, sim_fence_dist(phi + FENCE_STEP) + back, &x1, &y1);
			segment(x0, y0, x1, y1, 4.0f + tier * 3.0f, 4.2f,
				((k + tier) & 1) ? SEAT_A : SEAT_B);
		}
	}
}

void field_draw(void)
{
	/* 잔디: 원점이 홈플레이트. 외야까지 덮는 큰 평면 */
	DrawPlane(sim_to_rl(0, 60, 0), (Vector2){ 260, 260 }, GRASS);
	if (detail_on(D_STRIPES))
		draw_grass_stripes();
	if (detail_on(D_TRACK))
		draw_warning_track();
	draw_infield();
	draw_foul_lines();
	draw_fence();
	if (detail_on(D_POLES))
		draw_foul_poles();
	if (detail_on(D_STANDS))
		draw_stands();
}

/* 사람 모양: 몸통 캡슐 + 머리 + 글러브. p = 발 위치(raylib) */
/*
 * 구는 한 번만 만들어 GPU에 올려 두고(Model) 위치·크기·색만 바꿔 그린다.
 * DrawSphereEx는 부를 때마다 CPU에서 정점마다 sin/cos를 계산해 보내서,
 * 구 30개에 약 4ms가 들었다 (12/14 파이 측정: BB_DETAIL 255 → 239에서 draw_avg 10.5 → 6.5ms).
 * DrawModel은 이미 올라간 정점 버퍼를 그리라는 명령 하나라 CPU가 거의 안 든다.
 */
static Model g_sphere, g_cyl;
static int g_sphere_ok;

void field_init(void)
{
	g_sphere = LoadModelFromMesh(GenMeshSphere(1.0f, SPHERE_RINGS, SPHERE_SLICES));
	g_cyl = LoadModelFromMesh(GenMeshCylinder(1.0f, 1.0f, 8));	/* 바닥 중심이 원점, +Y로 높이 1 */
	g_sphere_ok = 1;
}

void field_free(void)
{
	if (g_sphere_ok) {
		UnloadModel(g_sphere);
		UnloadModel(g_cyl);
	}
	g_sphere_ok = 0;
}

void field_sphere(Vector3 c, float r, Color col)
{
	if (g_sphere_ok)
		DrawModel(g_sphere, c, r, col);
	else
		DrawSphereEx(c, r, SPHERE_RINGS, SPHERE_SLICES, col);
}

static void person(Vector3 p, Color body, int glove)
{
	if (!detail_on(D_PEOPLE)) {	/* 12/10 이전 모양: 캡슐 하나 */
		DrawCapsule((Vector3){ p.x, 0.4f, p.z }, (Vector3){ p.x, 1.4f, p.z }, 0.4f, 8, 4, body);
		return;
	}
	if (g_sphere_ok) {	/* 몸통: 원기둥 + 둥근 어깨 (캡슐 1개 ≈ 정점 430개를 배치에서 뺀다) */
		DrawModelEx(g_cyl, (Vector3){ p.x, 0.1f, p.z }, (Vector3){ 0, 1, 0 }, 0.0f,
			    (Vector3){ 0.34f, 1.15f, 0.34f }, body);
		field_sphere((Vector3){ p.x, 1.25f, p.z }, 0.34f, body);
	} else {
		DrawCapsule((Vector3){ p.x, 0.45f, p.z }, (Vector3){ p.x, 1.25f, p.z }, 0.35f, 8, 4, body);
	}
	field_sphere((Vector3){ p.x, 1.78f, p.z }, 0.24f, SKIN);
	field_sphere((Vector3){ p.x, 1.98f, p.z }, 0.2f, body);	/* 모자 */
	if (glove)
		field_sphere((Vector3){ p.x + 0.45f, 1.05f, p.z }, 0.17f, GLOVE);
}

/*
 * 수비수 9명 + 타석의 타자.
 * 색 = 팀: YOU가 치면 AI 팀(주황)이 수비, AI가 치면 YOU 팀(파랑)이 수비. 공을 처리하는 수비수는 금색.
 */
void fielders_draw(const struct scene *sc, float t)
{
	const struct hit *h = (sc->mode == SC_HIT) ? &sc->hit : NULL;
	Color def = sc->batter ? TEAM_YOU : TEAM_AI, bat = sc->batter ? TEAM_AI : TEAM_YOU;

	for (int i = 0; i < SIM_NFIELDERS; i++)
		person(fielder_at(h, i, t), (h && i == h->fielder) ? GOLD : def, 1);

	/* 우타자: 홈플레이트 3루 쪽(sim x 음수)에 선다. 타구가 나간 뒤에는 1루로 뛰는 대신 그대로 둔다 */
	person(sim_to_rl(-1.1f, 0.3f, 0), bat, 0);
}
