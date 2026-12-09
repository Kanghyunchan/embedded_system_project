/*
 * screen.h - 게임 스레드 ↔ 렌더 스레드 우편함                   팀 계약 (A·C)
 *
 * 예전에는 baseball·stadium 두 프로세스가 유닉스 소켓으로 메시지를 주고받았다 (link.c ↔ net.c).
 * 지금은 한 프로세스 안의 스레드 두 개라서 같은 주소 공간을 쓴다:
 *   - 게임 스레드(코어 1): 상태머신. 버튼·엔코더 read()에서 잠든다.
 *   - 렌더 스레드(코어 2): raylib 루프. 절대 기다리지 않는다.
 * 둘 사이는 전역 구조체 하나 + mutex + condvar. 직렬화·연결·재접속이 필요 없다.
 *
 * 한 타석의 흐름 (seq = 타석 번호)
 *   게임 → 렌더 : screen_ready(seq)        새 투구 대기, 화면 정지
 *   게임 → 렌더 : screen_hit(seq, ...)     타구 → 중계 장면 재생
 *            또는 screen_miss(seq, result) 헛스윙·루킹·파울 문구
 *   렌더 → 게임 : screen_anim_len(seq, ms) 타구 이벤트를 꺼내자마자: 재생 예정 시간
 *   렌더 → 게임 : screen_anim_done(seq)    재생 끝 → condvar로 게임 스레드를 깨운다
 *
 * 원칙: 화면은 선택이다. 렌더 스레드가 없으면(-n, 노트북 테스트) 게임 쪽 함수는 바로 돌아온다.
 */
#ifndef BB_SCREEN_IF_H
#define BB_SCREEN_IF_H

#include <stdint.h>
#include "game.h"
#include "sim.h"

#define SCREEN_GRACE_MS	2000	/* 재생 예정 시간에 더해 기다리는 여유 */

enum screen_ev_type {
	EV_NONE = 0,
	EV_READY,
	EV_HIT,
	EV_MISS,
};

/* 렌더 스레드가 한 번에 꺼내 가는 이벤트 (가장 최근 것 하나만 남는다) */
struct screen_event {
	int type;		/* enum screen_ev_type */
	uint32_t seq;
	int32_t batter;		/* 0 = YOU 타격, 1 = AI 타격 (game.half와 같다) */
	int32_t pitch;		/* enum pitch - 기대 타율 재시뮬레이션용 */
	int32_t err_ms;
	uint32_t clicks;
	int32_t result;		/* EV_MISS: R_WHIFF, R_LOOKING, R_EARLY, R_FOUL */
	struct hit hit;		/* EV_HIT: 결과, 타구 값, 궤적, 수비수 (약 13KB) */
};

/* 공통 */
void screen_init(void);			/* 프로세스 시작 때 한 번 (condvar 시계 설정) */
void screen_set_enabled(int on);	/* 렌더 스레드를 띄웠으면 1 */
void screen_request_quit(void);		/* ESC(렌더) 또는 Ctrl+C(게임) */
int screen_quit_requested(void);

/* 게임 스레드 쪽 */
void screen_ready(uint32_t seq, int batter);
void screen_hit(uint32_t seq, int batter, enum pitch p, long err_ms, unsigned clicks,
		const struct hit *h);
void screen_miss(uint32_t seq, int batter, enum result r);
/*
 * screen_hit 뒤에 부른다. first_ms 안에 렌더가 재생 시간을 알려 오면,
 * 그 시간 + SCREEN_GRACE_MS까지 재생 끝을 기다린다. 렌더가 없으면 바로 돌아온다.
 */
void screen_wait_anim(uint32_t seq, int first_ms);

/* 렌더 스레드 쪽 (매 프레임, 짧게 잠그고 복사만 한다) */
int screen_poll(struct screen_event *out);	/* 1 = 새 이벤트 있음 */
void screen_anim_len(uint32_t seq, uint32_t ms);
void screen_anim_done(uint32_t seq);

#endif /* BB_SCREEN_IF_H */
