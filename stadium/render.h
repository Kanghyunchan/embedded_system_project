/*
 * render.h - 렌더 스레드 진입점                              담당: C
 *
 * baseball(app/main.c)은 이 함수를 렌더 스레드에서 부르고, stadium(stadium/main.c)은
 * 노트북 단독 개발용으로 메인 스레드에서 부른다. raylib 헤더를 노출하지 않는다.
 */
#ifndef RENDER_H
#define RENDER_H

/*
 * demo = 1 : 우편함 대신 demo.c의 가짜 포물선을 3초마다 재생
 * max_frames >= 0 : 그만큼 그리고 끝,  shot != NULL : 끝나기 직전 화면 저장
 * ESC로 창을 닫거나 screen_request_quit()이 불리면 돌아온다. 반환 0.
 */
int render_run(int demo, long max_frames, const char *shot);

#endif /* RENDER_H */
