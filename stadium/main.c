/*
 * main.c - stadium (HDMI 중계 화면)                          담당: C
 *
 * 실행
 *   노트북:  make && ./stadium --demo      가짜 타구를 3초마다 재생 (Pi·드라이버 없이 개발)
 *            make fake && ./fake_game      sim.c로 만든 진짜 타구를 소켓으로 보냄 (A·B 코드 필요)
 *   파이:    make PLATFORM=DRM && taskset -c 2 ./stadium    (보통은 scripts/run.sh)
 *            ./stadium --bench             실험 4: 시뮬레이션 처리량 (화면 없음)
 *   공통:    --frames N  N프레임 뒤 종료,  --shot a.png  종료 직전 화면 저장 (문서·작업 일지용)
 *
 * 프레임마다: 소켓 확인 → 장면 시간 진행 → 그리기. 재생이 끝나면 ANIM_DONE을 한 번 보낸다.
 * 1초마다 stderr에 fps와 최악 프레임 시간을 찍는다 (실험 3).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static void draw_hud(const struct scene *sc, float t, float mc_avg, int mc_ok)
{
	/*
	 * 점수·이닝·카운트·주자는 그리지 않는다: LCD·LED의 몫이다 (설계 문서 "보여주지 않을 것").
	 * 화면은 타구 정보만: 비거리, 타구 속도, 발사각, 결과 문구, 기대 타율.
	 */
	if (sc->mode == SC_HIT && t >= sc->hit.hang_s) {
		DrawText(hit_text(sc->hit.r), 40, 40, 56, RAYWHITE);
		DrawText(TextFormat("%.0f m   %.0f km/h   %.0f deg",
				    sc->hit.dist_m, sc->hit.v0 * 3.6f, sc->hit.theta_deg),
			 40, 104, 28, RAYWHITE);
		if (mc_ok)
			DrawText(TextFormat("same swing x10000: hit %.0f%%", mc_avg * 100.0f),
				 40, 140, 24, LIGHTGRAY);
	} else if (sc->mode == SC_MISS) {
		DrawText(miss_text(sc->miss), 40, 40, 56, RAYWHITE);
	}
	/* TODO(C): 결과 문구 연출(크기·색), 홈런이면 "REPLAY" 표시 */
}

int main(int argc, char **argv)
{
	struct scene sc;
	Camera3D cam;
	int demo = 0;
	double demo_next_t = 0, fps_t0;
	float worst_ms = 0, mc_avg = 0;
	int frames = 0, mc_ok = 0;
	long max_frames = -1, total_frames = 0;
	const char *shot = NULL;

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--demo"))
			demo = 1;
		else if (!strcmp(argv[i], "--bench"))
			return mc_bench();
		else if (!strcmp(argv[i], "--frames") && i + 1 < argc)
			max_frames = atol(argv[++i]);
		else if (!strcmp(argv[i], "--shot") && i + 1 < argc)
			shot = argv[++i];
	}

	memset(&sc, 0, sizeof(sc));
	sc.mode = SC_WAIT;

	SetTraceLogLevel(LOG_WARNING);
	InitWindow(SCREEN_W, SCREEN_H, "stadium");
	SetTargetFPS(TARGET_FPS);
	camera_init(&cam);
	if (!demo && net_listen() < 0)
		fprintf(stderr, "stadium: socket listen failed, screen only\n");
	mc_start();
	fps_t0 = GetTime();

	while (!WindowShouldClose() && (max_frames < 0 || total_frames++ < max_frames)) {
		double now = GetTime();
		float t;

		if (demo) {
			if (now >= demo_next_t) {
				demo_next(&sc);
				sc.t_start = now;
				demo_next_t = now + 3.0;
			}
		} else {
			uint32_t prev = sc.seq;

			net_poll(&sc);		/* MSG_HIT이면 sc.mode = SC_HIT, t_start 설정, ANIM_LEN 송신 */
			if (sc.seq != prev && sc.mode == SC_HIT) {
				mc_ok = 0;
				mc_request(sc.pitch, sc.err_ms, sc.clicks);
			}
		}

		t = (float)(now - sc.t_start);
		if (sc.mode == SC_HIT && !sc.done_sent && t >= sc.anim_len_s) {
			if (!demo)
				net_send_done(sc.seq);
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

			DrawSphere(b, 0.6f, RAYWHITE);			/* 실제보다 크게: 화면에서 보이도록 */
			DrawCylinder((Vector3){ b.x, 0.02f, b.z }, 0.7f, 0.7f, 0.01f, 12,
				     (Color){ 0, 0, 0, 90 });		/* 바닥 그림자 */
			/* TODO(C): 궤적 꼬리 - path[0..현재]를 DrawLine3D로 */
		}
		EndMode3D();
		draw_hud(&sc, t, mc_avg, mc_ok);
		EndDrawing();

		/* 실험 3: 1초마다 fps와 가장 느린 프레임 */
		frames++;
		if (GetFrameTime() * 1000.0f > worst_ms)
			worst_ms = GetFrameTime() * 1000.0f;
		if (now - fps_t0 >= 1.0) {
			fprintf(stderr, "fps=%d worst_frame=%.1fms\n", frames, worst_ms);
			frames = 0;
			worst_ms = 0;
			fps_t0 = now;
		}
	}
	if (shot)
		TakeScreenshot(shot);
	CloseWindow();
	return 0;
}
