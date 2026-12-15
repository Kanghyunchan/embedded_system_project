/*
 * game.h - 게임 규칙 (판정·진루·점수)                       담당: B
 *
 * 하드웨어를 전혀 모른다. 그래서 노트북에서 test/test_game.c로 테스트할 수 있다.
 */
#ifndef GAME_H
#define GAME_H

enum pitch {
	PITCH_FAST = 1,		/* 직구, 스윗스팟 0.40초 */
	PITCH_CURVE = 2,	/* 변화구, 스윗스팟 0.60초 */
};

enum result {
	R_LOOKING,	/* 부저 후 1.2초 안에 안 돌림 → 루킹 스트라이크 */
	R_EARLY,	/* 부저 전에 돌림 → 헛스윙 스트라이크 */
	R_WHIFF,	/* 오차 200ms 초과 → 헛스윙 스트라이크 */
	R_FOUL,		/* 방향 45° 초과 → 2스트라이크 전이면 +1, 이후 유지 */
	R_OUT_GROUND,
	R_OUT_FLY,
	R_SINGLE,
	R_DOUBLE,
	R_TRIPLE,
	R_HOMER,
};

/* apply()의 반환값 */
enum flow {
	FLOW_CONTINUE = 0,
	FLOW_CHANGE = 1,	/* 3아웃 → 공수 교대 */
	FLOW_GAME_OVER = 2,
};

#define SWEET_FAST_MS	400
#define SWEET_CURVE_MS	600
#define SWING_TIMEOUT_MS 1200
#define FULL_SWING_CLICKS 8	/* 이 이상이면 풀스윙 (4명 실측 중앙 9~12클릭 반영: 기존 4에서는 85%가 자동 풀스윙) */

struct game {
	int innings;		/* 총 이닝 (기본 1, 실행 인자 -i) */
	int inning;		/* 1부터 */
	int half;		/* 0 = 초(YOU 타격, AI 투구), 1 = 말(AI 타격, YOU 투구) */
	int score[2];		/* [0] = YOU, [1] = AI */
	int strikes;
	int outs;
	unsigned bases;		/* bit0 = 1루, bit1 = 2루, bit2 = 3루 */
	int last_runs;		/* 방금 타석의 득점 */
};

void game_init(struct game *g, int innings);

/* 스윗스팟 (ms) */
int sweet_spot_ms(enum pitch p);

struct hit;	/* sim.h */

/*
 * 판정 (확장판: 판정표 대신 물리 엔진). sim_swing()을 부르고 out->r을 돌려준다.
 * err_ms = (t1 - t0) - 스윗스팟, clicks = 150ms 창 안의 클릭 수, seed = 잡음용.
 * out에는 렌더러로 보낼 궤적까지 채워진다.
 * R_LOOKING, R_EARLY는 호출 전에 응용이 걸러낸다.
 */
enum result judge(enum pitch p, long err_ms, unsigned clicks, unsigned seed, struct hit *out);

/* 카운트·진루·득점 갱신 */
enum flow apply(struct game *g, enum result r);

/* LCD 2줄용 짧은 문구 (9칸 이내) */
const char *result_text(enum result r);

#endif /* GAME_H */
