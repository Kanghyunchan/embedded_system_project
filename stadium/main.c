/*
 * main.c - stadium: 렌더러 단독 실행 (노트북 개발·실험 4용)     담당: C
 *
 * 게임 본체는 app/의 baseball 하나다. 렌더러는 그 안의 스레드로 돈다.
 * 이 프로그램은 드라이버·Pi 없이 화면만 만들고 확인하기 위한 것이다.
 *
 *   ./stadium --demo        가짜 포물선을 3초마다 재생 (기본값)
 *   ./stadium --fake        sim.c로 만든 진짜 타구를 우편함으로 (게임 스레드 흉내, fake.c)
 *   ./stadium --bench       실험 4: 시뮬레이션 처리량 (화면 없음)
 *   --frames N  N프레임 뒤 종료,  --shot a.png  종료 직전 화면 저장 (문서·작업 일지용)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stadium.h"

int main(int argc, char **argv)
{
	int demo = 1, fake = 0;
	long max_frames = -1;
	const char *shot = NULL;

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--demo"))
			demo = 1;
		else if (!strcmp(argv[i], "--fake"))
			fake = 1, demo = 0;
		else if (!strcmp(argv[i], "--bench"))
			return mc_bench();
		else if (!strcmp(argv[i], "--frames") && i + 1 < argc)
			max_frames = atol(argv[++i]);
		else if (!strcmp(argv[i], "--shot") && i + 1 < argc)
			shot = argv[++i];
	}

	screen_init();
	if (fake) {
		screen_set_enabled(1);
		fake_start();
	}
	render_run(demo, max_frames, shot);
	screen_request_quit();
	return 0;
}
