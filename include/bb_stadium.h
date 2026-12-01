/*
 * bb_stadium.h - 게임(baseball) ↔ 렌더러(stadium) 메시지       팀 계약 (A·C)
 *
 * 유닉스 도메인 소켓, SOCK_SEQPACKET: 메시지 경계가 유지되고 순서가 보장된다.
 * stadium이 서버(listen), baseball이 클라이언트(connect).
 * 렌더러는 선택 연결이다. 없거나 죽어도 게임은 LCD·LED로 계속된다.
 *
 * 한 타석의 흐름 (seq = 타석 번호, 투구마다 1씩 증가)
 *   baseball → stadium : MSG_READY(seq)          새 투구 대기, 화면 정지
 *   baseball → stadium : MSG_HIT(seq, hit)       타구 → 중계 장면 재생
 *                     또는 MSG_MISS(seq, result) 헛스윙·루킹·파울 문구
 *   stadium → baseball : MSG_ANIM_LEN(seq, ms)   MSG_HIT을 받자마자: 재생 예정 시간(리플레이 포함)
 *   stadium → baseball : MSG_ANIM_DONE(seq)      재생 끝
 *   baseball은 ANIM_LEN + 2초까지만 기다린다. seq가 다른 응답은 버린다.
 *
 * 바꿀 때는 A와 C가 같이 확인한다. 구조체 크기가 바뀌면 두 프로그램을 같이 다시 빌드한다.
 */
#ifndef BB_STADIUM_H
#define BB_STADIUM_H

#include <stdint.h>
#include "sim.h"	/* struct hit (app/sim.h) */

#define BB_STADIUM_SOCK	"/tmp/bb_stadium.sock"
#define BB_ANIM_GRACE_MS 2000	/* ANIM_LEN에 더해 기다리는 여유 */

enum bb_msg_type {
	MSG_READY = 1,
	MSG_HIT,
	MSG_MISS,
	MSG_ANIM_LEN,
	MSG_ANIM_DONE,
};

struct bb_msg_hdr {
	uint32_t type;		/* enum bb_msg_type */
	uint32_t seq;		/* 타석(투구) 번호 */
};

struct bb_msg_ready {
	struct bb_msg_hdr h;
};

struct bb_msg_hit {
	struct bb_msg_hdr h;
	int32_t pitch;		/* enum pitch - 기대 타율 계산(같은 조건 재시뮬레이션)용 */
	int32_t err_ms;
	uint32_t clicks;
	struct hit hit;		/* 결과, 타구 값, 궤적, 수비수 */
};

struct bb_msg_miss {
	struct bb_msg_hdr h;
	int32_t result;		/* R_WHIFF, R_LOOKING, R_EARLY, R_FOUL */
};

struct bb_msg_anim_len {
	struct bb_msg_hdr h;
	uint32_t ms;		/* 재생 예정 시간 */
};

struct bb_msg_anim_done {
	struct bb_msg_hdr h;
};

/* 받는 쪽 버퍼는 가장 큰 메시지 크기로 */
#define BB_MSG_MAX	sizeof(struct bb_msg_hit)

#endif /* BB_STADIUM_H */
