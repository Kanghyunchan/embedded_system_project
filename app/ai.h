/*
 * ai.h - 컴퓨터 상대 (투수·타자)                              담당: B
 *
 * 원칙: AI는 반칙하지 않는다.
 *   - 타자 AI는 사람과 똑같은 입력(타이밍 오차 err_ms, 클릭 수)만 만든다.
 *     결과는 사람과 같은 judge() → sim.c 물리 엔진이 정한다.
 *   - AI는 사람이 고른 구종을 모른다. 구종을 "예측"하고, 틀리면 스윗스팟 차이(200ms)만큼 늦거나 빠르다.
 *     → 사람이 직구·변화구를 섞어 던질 이유가 생긴다.
 * 하드웨어를 모르므로 노트북에서 make ai 로 난이도별 타율을 확인한다 (test/test_ai.c).
 */
#ifndef AI_H
#define AI_H

#include "game.h"

enum ai_level {
	AI_EASY = 0,
	AI_HARD = 1,
};

struct ai {
	enum ai_level level;
	unsigned rng;		/* rand_r 상태. 전역 rand()와 섞이지 않게 따로 둔다 */
	enum pitch last[2];	/* 투수 AI: 최근 두 구종 (같은 공 3연속 방지, HARD) */
};

void ai_init(struct ai *ai, enum ai_level level, unsigned seed);

/* 투수 AI: 사람 타석에서 던질 구종 */
enum pitch ai_choose_pitch(struct ai *ai, const struct game *g);

/*
 * 타자 AI: 사람이 던진 구종 p에 대한 스윙.
 * 0 = 안 침 (루킹 스트라이크), 1 = 침 → *err_ms, *clicks 채움 (사람의 엔코더 입력과 같은 뜻)
 */
int ai_swing(struct ai *ai, enum pitch p, const struct game *g, long *err_ms, unsigned *clicks);

const char *ai_level_name(enum ai_level l);

#endif /* AI_H */
