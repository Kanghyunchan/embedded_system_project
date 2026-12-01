/*
 * link.h - 렌더러(stadium) 연결                              담당: A
 *
 * 원칙: 렌더러는 선택이다. 어떤 실패도 게임을 멈추거나 죽이지 않는다.
 *   - 연결이 없으면 모든 함수가 아무것도 안 하고 바로 돌아온다.
 *   - 보내다 실패하면 소켓을 닫고 "없음" 상태로 바꾼다.
 *   - 투구마다 link_try_connect()로 다시 붙어 본다 (실행 순서 무관, 재시작 가능).
 */
#ifndef LINK_H
#define LINK_H

#include <stdint.h>
#include "game.h"
#include "sim.h"

void link_init(void);			/* SIGPIPE 무시. main 시작 때 한 번 */
void link_try_connect(void);		/* 연결 없으면 논블로킹으로 한 번 시도 */
int link_connected(void);
void link_close(void);

void link_ready(uint32_t seq);
void link_hit(uint32_t seq, enum pitch p, long err_ms, unsigned clicks, const struct hit *h);
void link_miss(uint32_t seq, enum result r);

/*
 * MSG_HIT 뒤에 부른다. ANIM_LEN(seq)을 받으면 그 시간 + 2초까지 ANIM_DONE(seq)을 기다린다.
 * ANIM_LEN이 first_ms 안에 안 오면 포기한다. seq가 다른 메시지는 버린다.
 * 연결이 없으면 바로 돌아온다.
 */
void link_wait_anim(uint32_t seq, int first_ms);

#endif /* LINK_H */
