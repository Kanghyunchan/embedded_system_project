/*
 * ai.h - 컴퓨터 상대 (투수·타자)                              담당: B
 *
 * AI는 사람과 같은 입력(err_ms, 클릭 수)만 만들고, 결과는 같은 judge()가 정한다.
 * 사람이 고른 구종은 모르고 예측만 한다. 틀리면 스윗스팟 차이(200ms)만큼 어긋난다.
 * 난이도별 타율은 노트북에서 make ai로 확인한다 (test/test_ai.c).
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
