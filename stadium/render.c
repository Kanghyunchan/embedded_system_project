/*
 * render.c - HDMI 중계 화면 루프 (렌더 스레드)               담당: C
 *
 * 게임에서는 baseball의 렌더 스레드(코어 2)가 render_run()을 부른다 (app/main.c).
 * 노트북 단독 개발은 stadium/main.c (./stadium --demo, --fake).
 *
 * 프레임마다: 우편함 확인(screen_poll) → 장면 시간 진행 → 그리기.
 * 타구를 꺼내면 바로 재생 시간을 알리고(screen_anim_len), 재생이 끝나면 한 번 screen_anim_done.
 * 이 루프는 절대 기다리지 않는다: 우편함은 잠그고 복사만, 기대 타율은 다른 스레드(코어 3).
 * 1초마다 stderr에 fps와 최악 프레임 시간을 찍는다 (실험 3).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include "stadium.h"

static const char *miss_text(int32_t r)
{
	switch (r) {
	case R_WHIFF:	return "SWING AND MISS";
	case R_LOOKING:	return "LOOKING STRIKE";
	case R_EARLY:	return "EARLY SWING";
	case R_FOUL:	return "FOUL BALL";
	}
	return "";
}

static const char *hit_text(int32_t r)
{
	switch (r) {
	case R_SINGLE:		return "SINGLE";
	case R_DOUBLE:		return "DOUBLE";
	case R_TRIPLE:		return "TRIPLE";
	case R_HOMER:		return "HOME RUN!";
	case R_OUT_FLY:		return "FLY OUT";
	case R_OUT_GROUND:	return "GROUND OUT";
	case R_FOUL:		return "FOUL BALL";
	}
	return "";
}

/*
 * 궤적 꼬리: 받은 궤적(10ms 간격 점) 중 지금까지 지나온 구간을 선으로 잇는다.
 * 물리를 다시 계산하지 않는다. 최대 800선이라 60fps에 부담이 없다.
 * 공이 떨어진 뒤에는 착지 지점에 고리를 그려 "어디까지 갔는지"를 남긴다.
 */
static void draw_trail(const struct hit *h, float t)
{
	Color c = { 255, 240, 120, 200 };

	/* 20ms 간격(점 2개마다)으로: 선 하나 = 정점 2개, 배치 한도(GLES2 정점 8192개)를 아끼려고 */
	int prev = 0;

	for (int i = 2; i < h->n && h->path[i].t <= t; i += 2) {
		DrawLine3D(sim_to_rl(h->path[prev].x, h->path[prev].y, h->path[prev].z),
			   sim_to_rl(h->path[i].x, h->path[i].y, h->path[i].z), c);
		prev = i;
	}
	if (t >= h->hang_s)
		DrawCircle3D(sim_to_rl(h->land_x, h->land_y, 0.12f), 1.6f, (Vector3){ 1, 0, 0 }, 90.0f, c);
}

/* 결과별 색: 홈런 금색, 안타 하늘색, 아웃 회색 */
static Color result_color(int32_t r)
{
	if (r == R_HOMER)
		return GOLD;
	if (r == R_SINGLE || r == R_DOUBLE || r == R_TRIPLE)
		return SKYBLUE;
	return LIGHTGRAY;
}

/* 화면 가운데 정렬 */
static void center_text(const char *s, int y, int size, Color c)
{
	DrawText(s, (SCREEN_W - MeasureText(s, size)) / 2, y, size, c);
}

static void draw_hud(const struct scene *sc, float t, float mc_avg, int mc_ok)
{
	/*
	 * 점수·이닝·카운트·주자는 그리지 않는다: LCD·LED의 몫이다 (설계 문서 "보여주지 않을 것").
	 * 화면은 타구 정보만: 누가 치는지, 비거리, 타구 속도, 발사각, 결과 문구, 기대 타율.
	 */
	DrawText(sc->batter ? "AI AT BAT" : "YOU AT BAT", SCREEN_W - 230, 10, 28,
		 sc->batter ? ORANGE : SKYBLUE);
	if (sc->mode == SC_HIT && t >= sc->hit.hang_s) {
		/* 결과 띠: 반투명 검은 바탕 위에 가운데 정렬. 잔디 초록 위에서도 글자가 읽히게 */
		DrawRectangle(0, 48, SCREEN_W, 150, (Color){ 0, 0, 0, 110 });
		center_text(hit_text(sc->hit.r), 60, sc->hit.r == R_HOMER ? 72 : 60,
			    result_color(sc->hit.r));
		center_text(TextFormat("%.0f m   %.0f km/h   %.0f deg",
				       sc->hit.dist_m, sc->hit.v0 * 3.6f, sc->hit.theta_deg),
			    134, 28, RAYWHITE);
		if (mc_ok)
			center_text(TextFormat("same swing x10000: hit %.0f%%", mc_avg * 100.0f),
				    166, 24, LIGHTGRAY);
	} else if (sc->mode == SC_MISS) {
		DrawRectangle(0, 48, SCREEN_W, 90, (Color){ 0, 0, 0, 110 });
		center_text(miss_text(sc->miss), 64, 60, LIGHTGRAY);
	}
}

/* 우편함 이벤트 → 장면. 예전 net_poll()이 메시지마다 하던 일 */
void scene_apply(struct scene *sc, const struct screen_event *ev, double now)
{
	sc->seq = ev->seq;
	sc->batter = ev->batter;
	switch (ev->type) {
	case EV_READY:
		sc->mode = SC_WAIT;
		break;
	case EV_HIT:
		sc->hit = ev->hit;
		sc->pitch = ev->pitch;
		sc->err_ms = ev->err_ms;
		sc->clicks = ev->clicks;
		sc->mode = SC_HIT;
		sc->done_sent = 0;
		sc->t_start = now;
		sc->anim_len_s = scene_anim_len(&sc->hit);
		/* 게임 스레드가 이 값 + 2초까지만 기다린다. 실제 재생 시간과 같아야 한다 */
		screen_anim_len(ev->seq, (uint32_t)(sc->anim_len_s * 1000.0f));
		break;
	case EV_MISS:
		sc->mode = SC_MISS;
		sc->miss = ev->result;
		sc->t_start = now;
		break;
	}
}

/*
 * raylib DRM 모드는 InitWindow에서 터미널(stdin)의 ISIG를 꺼서 Ctrl+C가 시그널이 되지 않게 한다
 * (키 입력을 직접 읽으려고). 그러면 baseball을 Ctrl+C로 끌 수 없다 (2026-12-02 작업 일지 ⑥).
 * ISIG만 다시 켠다: Ctrl+C → SIGINT → 게임 스레드가 받아서 정리하고 끝낸다.
 * 나머지 설정(에코 끄기 등)은 raylib 것을 그대로 두고, CloseWindow가 원래대로 되돌린다.
 */
static void keep_ctrl_c(void)
{
	struct termios t;

	if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &t) == 0) {
		t.c_lflag |= ISIG;
		tcsetattr(STDIN_FILENO, TCSANOW, &t);
	}
}

int render_run(int demo, long max_frames, const char *shot)
{
	static struct scene sc;		/* struct hit 포함 약 13KB: 스레드 스택 대신 static */
	static struct screen_event ev;
	Camera3D cam;
	double demo_next_t = 0, fps_t0;
	float worst_ms = 0, mc_avg = 0;
	float draw_sum = 0, draw_max = 0;	/* 실험 3: 한 프레임의 일에 든 시간 (모니터 대기 제외) */
	int frames = 0, mc_ok = 0;
	long total_frames = 0;

	memset(&sc, 0, sizeof(sc));
	sc.mode = SC_WAIT;

	SetTraceLogLevel(LOG_WARNING);
	InitWindow(SCREEN_W, SCREEN_H, "stadium");
	SetTargetFPS(TARGET_FPS);
	keep_ctrl_c();
	camera_init(&cam);
	field_init();
	mc_start();
	fps_t0 = GetTime();

	while (!WindowShouldClose() && !screen_quit_requested() &&
	       (max_frames < 0 || total_frames++ < max_frames)) {
		double now = GetTime();	/* 이 프레임의 일이 시작된 시각 */
		float t, draw_ms;

		if (demo) {
			if (now >= demo_next_t) {
				demo_next(&sc);
				sc.t_start = now;
				demo_next_t = now + 3.0;
			}
		} else if (screen_poll(&ev)) {
			scene_apply(&sc, &ev, now);
			if (sc.mode == SC_HIT) {
				mc_ok = 0;
				mc_request(sc.pitch, sc.err_ms, sc.clicks);
			}
		}

		t = (float)(now - sc.t_start);
		if (sc.mode == SC_HIT && !sc.done_sent && t >= sc.anim_len_s) {
			if (!demo)
				screen_anim_done(sc.seq);
			sc.done_sent = 1;
		}
		if (mc_result(&mc_avg))
			mc_ok = 1;
		camera_update(&cam, &sc, t);

		BeginDrawing();
		ClearBackground((Color){ 18, 24, 38, 255 });
		BeginMode3D(cam);
		field_draw();
		fielders_draw(&sc, t);
		if (sc.mode == SC_HIT) {
			Vector3 b = ball_at(&sc.hit, t);

			field_sphere(b, 0.6f, RAYWHITE);		/* 실제보다 크게: 화면에서 보이도록 */
			DrawCylinder((Vector3){ b.x, 0.02f, b.z }, 0.7f, 0.7f, 0.01f, 12,
				     (Color){ 0, 0, 0, 90 });		/* 바닥 그림자 */
			if (detail_on(32))
				draw_trail(&sc.hit, t);
		}
		EndMode3D();
		draw_hud(&sc, t, mc_avg, mc_ok);
		/*
		 * 그리는 시간 = 우편함 확인부터 그리기 명령을 다 낼 때까지. EndDrawing() 안의 모니터 대기(vsync)는 뺀다.
		 * worst_frame은 대기까지 포함해서 항상 16.7ms라 여유가 안 보인다 → 이 값이 16.7ms보다 얼마나 작은지가 여유.
		 * 한계: CPU가 명령을 만드는 시간이다. GPU가 실제로 그리는 시간은 따로(비동기)라 여기 안 잡힌다.
		 */
		draw_ms = (float)((GetTime() - now) * 1000.0);
		draw_sum += draw_ms;
		if (draw_ms > draw_max)
			draw_max = draw_ms;
		EndDrawing();

		/* 실험 3: 1초마다 fps와 가장 느린 프레임 */
		frames++;
		if (GetFrameTime() * 1000.0f > worst_ms)
			worst_ms = GetFrameTime() * 1000.0f;
		if (now - fps_t0 >= 1.0) {
			fprintf(stderr, "fps=%d worst_frame=%.1fms draw_avg=%.2fms draw_max=%.2fms\n",
				frames, worst_ms, draw_sum / (frames ? frames : 1), draw_max);
			frames = 0;
			worst_ms = 0;
			draw_sum = 0;
			draw_max = 0;
			fps_t0 = now;
		}
	}
	if (shot)
		TakeScreenshot(shot);
	field_free();
	CloseWindow();
	return 0;
}
